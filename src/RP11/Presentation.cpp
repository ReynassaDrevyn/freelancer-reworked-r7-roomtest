#include "RP11.h"
#include <algorithm>
#include <cstring>
#include <d3dcompiler.h>
#include <filesystem>
#include <wincodec.h>
namespace {
const char GammaShader[] = R"(
Texture2D Scene:register(t0);Texture1D<float4> Ramp:register(t1);
struct Vertex {float4 position:SV_Position;};
Vertex VSMain(uint id:SV_VertexID) {Vertex v;v.position=float4(id==2?3:-1,id==1?3:-1,0,1);return v;}
float4 PSMain(Vertex v):SV_Target {
 float4 c=Scene.Load(int3(v.position.xy,0));
 float3 x=saturate(c.rgb)*255;int3 lo=int3(x);int3 hi=min(lo+1,255);float3 t=frac(x);
 return float4(lerp(Ramp.Load(int2(lo.r,0)).r,Ramp.Load(int2(hi.r,0)).r,t.r),
               lerp(Ramp.Load(int2(lo.g,0)).g,Ramp.Load(int2(hi.g,0)).g,t.g),
               lerp(Ramp.Load(int2(lo.b,0)).b,Ramp.Load(int2(hi.b,0)).b,t.b),c.a);
})";
}
HRESULT FDirectX11::LoadMemory(unsigned size, const void *bytes, void **out) {
  rp11::Image image;
  std::string error;
  if (!rp11::DecodeImage(bytes, size, image, error))
    return E_INVALIDARG;
  return LoadImage(image, out);
}
HRESULT FDirectX11::InitializePresentation() {
  ComPtr<ID3D11Device1> dev1;
  HRESULT hr = device.As(&dev1);
  if (FAILED(hr))
    return hr;
  hr = context.As(&context1);
  if (FAILED(hr))
    return hr;
  D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
  hr = dev1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION,
                                      __uuidof(ID3D11Device), nullptr,
                                      &auxiliaryState);
  if (FAILED(hr))
    return hr;
  ComPtr<ID3DBlob> vs, ps, error;
  ++metrics.compiles;
  hr = D3DCompile(GammaShader, sizeof(GammaShader), "RP11 gamma", nullptr,
                  nullptr, "VSMain", "vs_5_0", 0, 0, &vs, &error);
  if (FAILED(hr))
    return hr;
  ++metrics.compiles;
  hr = D3DCompile(GammaShader, sizeof(GammaShader), "RP11 gamma", nullptr,
                  nullptr, "PSMain", "ps_5_0", 0, 0, &ps, &error);
  if (FAILED(hr))
    return hr;
  hr = device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(),
                                  nullptr, gammaVs.Put(metrics));
  if (FAILED(hr))
    return hr;
  hr = device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(),
                                 nullptr, gammaPs.Put(metrics));
  if (FAILED(hr))
    return hr;
  D3D11_TEXTURE1D_DESC desc{};
  desc.Width = 256;
  desc.MipLevels = desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_R16G16B16A16_UNORM;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  hr = device->CreateTexture1D(&desc, nullptr, gammaTexture.Put(metrics,2048));
  if (FAILED(hr))
    return hr;
  return device->CreateShaderResourceView(gammaTexture.Get(), nullptr,
                                          gammaResource.Put(metrics));
}
HRESULT FDirectX11::ComposeFrame(bool overlay) {
  if (!target || !presentTarget || !auxiliaryState) {
    CancelGpuFrame();
    return E_FAIL;
  }
  if(!overlay) {
    // Screenshot/LockBuffer composition is not a presented frame. Cancel its
    // measurement rather than duplicate or truncate a live scene interval.
    CancelGpuFrame();gpuFrameAttempted=true;
  } else if(!gpuFrameAttempted)BeginGpuFrame(false); // recovery clear/swap
  if(gpuSceneOpen && gpuTiming) {
    // Missing EndScene: retain an invalid sample, never invent scene duration.
    gpuTiming->ring.EndFrame();gpuSceneOpen=false;
  }
  auto* timing=overlay && gpuTiming?&gpuTiming->ring:nullptr;
  if(timing)timing->BeginPass(rp11::gpu::Pass::Composition);
  ComPtr<ID3DDeviceContextState> previous;
  context1->SwapDeviceContextState(auxiliaryState.Get(), &previous);
  context->ClearState();
  D3D11_TEXTURE2D_DESC desc{};
  target->GetDesc(&desc);
  D3D11_VIEWPORT full{0, 0, float(desc.Width), float(desc.Height), 0, 1};
  if (gammaEnabled) {
    unsigned short ramp[256][4];
    for (unsigned i = 0; i < 256; ++i) {
      for (unsigned c = 0; c < 3; ++c)
        ramp[i][c] = gamma[c][i];
      ramp[i][3] = 65535;
    }
    context->UpdateSubresource(gammaTexture.Get(), 0, nullptr, ramp,
                               sizeof(ramp), 0);
    metrics.uploadBytes+=sizeof(ramp);
    context->OMSetRenderTargets(1, presentView.GetAddressOf(), nullptr);
    context->RSSetViewports(1, &full);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(gammaVs.Get(), nullptr, 0);
    context->PSSetShader(gammaPs.Get(), nullptr, 0);
    ID3D11ShaderResourceView *resources[] = {targetResource.Get(),
                                             gammaResource.Get()};
    context->PSSetShaderResources(0, 2, resources);
    context->Draw(3, 0);++metrics.draws;++metrics.primitives;
    ID3D11ShaderResourceView *none[2]{};
    context->PSSetShaderResources(0, 2, none);
  } else
    context->CopyResource(presentTarget.Get(), target.Get());
  if(timing)timing->EndPass(rp11::gpu::Pass::Composition,!gammaEnabled);
  if (overlay && overlayCallback) {
    context->OMSetRenderTargets(1, presentView.GetAddressOf(), nullptr);
    context->RSSetViewports(1, &full);
    if(timing)timing->BeginPass(rp11::gpu::Pass::Overlay);
    overlayCallback(overlayUser);
    if(timing)timing->EndPass(rp11::gpu::Pass::Overlay);
  }
  // The auxiliary state must retain no swap-chain references across
  // ResizeBuffers.
  context->ClearState();
  context1->SwapDeviceContextState(previous.Get(), nullptr);
  if(timing)timing->EndFrame();
  PublishDetail(false);
  if(overlay)gpuFrameAttempted=false;
  return S_OK;
}
HRESULT FDirectX11::FinishOffscreenFrame() {
  if (swap)
    return E_INVALIDARG;
  return ComposeFrame(true);
}
HRESULT FDirectX11::ReadbackFinal(std::vector<uint8_t> &pixels) {
  return ReadSurface(presentTarget.Get(), pixels);
}
HRESULT FDirectX11::ResizeOffscreen(unsigned width, unsigned height) {
  if (swap || screenLocked)
    return E_INVALIDARG;
  HRESULT hr = CreateTargets(width, height, true);
  if (SUCCEEDED(hr)) {
    mode.Width = width;
    mode.Height = height;
  }
  return hr;
}
GENRESULT DACOM_API FDirectX11::LockBuffer(void *out) {
  if (!out || screenLocked)
    return GR_INVALID_PARMS;
  HRESULT hr = ComposeFrame(false);
  if (FAILED(hr))
    return hr;
  hr = ReadbackFinal(lockedScreen);
  if (FAILED(hr))
    return hr;
  D3D11_TEXTURE2D_DESC desc{};
  presentTarget->GetDesc(&desc);
  *static_cast<FRpTextureLock *>(out) = {
      desc.Width, desc.Height, desc.Width * 4, lockedScreen.data(), 7};
  screenLocked = true;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::UnlockBuffer() {
  if (!screenLocked)
    return GR_GENERIC;
  lockedScreen.clear();
  screenLocked = false;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetRendererStats(FRpRendererStats *out) {
  if (!out)
    return GR_INVALID_PARMS;
  *out = {};
  out->drawCalls = drawCalls;
  out->retainedCpuBytes = CpuTextureBytes();
  out->shaderVariants = unsigned(programs.size());
  out->shaderCompiles = compileCount;
  out->warmupMilliseconds = warmupMs;
  out->width = mode.Width;
  out->height = mode.Height;
  for (auto texture : textures)
    for (unsigned mip = 0; mip < texture->mips; ++mip) {
      unsigned w = std::max(1u, texture->width >> mip),
               h = std::max(1u, texture->height >> mip);
      out->textureBytes += std::uint64_t(rp11::RowPitch(
                               texture->pf >= 10 ? texture->pf : 7, w)) *
                           rp11::Rows(texture->pf, h) * texture->faces;
    }
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::PrintScreen(void *parent,
                                            const char *fileName) {
  if (parent || !fileName || !*fileName)
    return GR_INVALID_PARMS;
  std::filesystem::path path(fileName);
  auto ext = path.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return char(std::tolower(c)); });
  if (ext != ".png" && ext != ".bmp")
    return GR_INVALID_PARMS;
  HRESULT hr = ComposeFrame(false);
  if (FAILED(hr))
    return hr;
  std::vector<uint8_t> pixels;
  hr = ReadbackFinal(pixels);
  if (FAILED(hr))
    return hr;
  D3D11_TEXTURE2D_DESC desc{};
  presentTarget->GetDesc(&desc);
  HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  struct ComScope {
    bool initialized;
    ~ComScope() {
      if (initialized)
        CoUninitialize();
    }
  } scope{SUCCEEDED(init)};
  if (FAILED(init) && init != RPC_E_CHANGED_MODE)
    return init;
  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;
  hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                        IID_PPV_ARGS(&factory));
  if (FAILED(hr))
    return hr;
  hr = factory->CreateStream(&stream);
  if (FAILED(hr))
    return hr;
  hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
  if (FAILED(hr))
    return hr;
  hr = factory->CreateEncoder(ext == ".png" ? GUID_ContainerFormatPng
                                            : GUID_ContainerFormatBmp,
                              nullptr, &encoder);
  if (FAILED(hr))
    return hr;
  hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
  if (FAILED(hr))
    return hr;
  hr = encoder->CreateNewFrame(&frame, nullptr);
  if (FAILED(hr))
    return hr;
  hr = frame->Initialize(nullptr);
  if (FAILED(hr))
    return hr;
  hr = frame->SetSize(desc.Width, desc.Height);
  if (FAILED(hr))
    return hr;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  hr = frame->SetPixelFormat(&format);
  if (FAILED(hr))
    return hr;
  ComPtr<IWICBitmap> bitmap;
  hr = factory->CreateBitmapFromMemory(
      desc.Width, desc.Height, GUID_WICPixelFormat32bppBGRA, desc.Width * 4,
      unsigned(pixels.size()), pixels.data(), &bitmap);
  if (FAILED(hr))
    return hr;
  hr = frame->WriteSource(bitmap.Get(), nullptr);
  if (FAILED(hr))
    return hr;
  hr = frame->Commit();
  if (FAILED(hr))
    return hr;
  return encoder->Commit();
}
