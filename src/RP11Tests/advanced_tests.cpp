#include "../RP11/RP11.h"
#include "../freelancer/Client/dev/OverlayModel.h"
#include "../thirdparty/imgui/backends/imgui_impl_dx11.h"
#include "../thirdparty/imgui/imgui.h"
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <wincodec.h>
extern void require(bool, const char *);
extern void good(GENRESULT, const char *);
extern void reset(FDirectX11 &);
extern void solid(FDirectX11 &, uint32_t, unsigned);
extern std::vector<uint8_t> pixels(FDirectX11 &);
namespace {
unsigned bits(float f) {
  unsigned u;
  std::memcpy(&u, &f, 4);
  return u;
}
const float Identity[] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
struct LitVertex {
  float x, y, z, nx, ny, nz;
  unsigned color;
  float u, v;
};
void quad(FDirectX11 &r) {
  LitVertex v[] = {{-1, 1, -.5f, 0, 0, -1, ~0u, 0, 0},
                   {1, 1, -.5f, 0, 0, -1, ~0u, 1, 0},
                   {1, -1, -.5f, 0, 0, -1, ~0u, 1, 1},
                   {-1, -1, -.5f, 0, 0, -1, ~0u, 0, 1}};
  good(r.DrawPrimitive(6, 0x152, v, 4, nullptr), "lit quad");
}
void basic(FDirectX11 &r) {
  reset(r);
  r.SetRenderState(D3DRS_LIGHTING, 0);
  r.SetRenderState(D3DRS_FOGENABLE, 0);
  r.SetTextureStageTexture(1, nullptr);
  r.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  r.SetPipelineState(0, 1);
  r.SetPipelineState(6, 2);
  r.SetPipelineState(1, 1);
  r.SetModelview(Identity);
  float projection[16];
  rp11::Identity(projection);
  r.SetProjection(projection);
}
std::array<unsigned, 3> center(FDirectX11 &r) {
  auto p = pixels(r);
  size_t i = (8 * 16 + 8) * 4;
  return {p[i + 2], p[i + 1], p[i]};
}
void *texture(FDirectX11 &r, unsigned color) {
  unsigned pf = 7;
  void *h = nullptr;
  good(r.CreateTexture(1, 1, &pf, 1, 0, &h), "create stage texture");
  good(r.SetTextureLevelData(h, 0, 1, 1, 4, &pf, &color, nullptr, nullptr),
       "upload stage texture");
  return h;
}
void hostileOverlay(void *user) {
  auto r = static_cast<FDirectX11 *>(user);
  r->GetNativeContext()->IASetPrimitiveTopology(
      D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
  r->GetNativeContext()->PSSetShader(nullptr, nullptr, 0);
}
void imguiOverlay(void *) {
  ImGui_ImplDX11_NewFrame();
  auto &io = ImGui::GetIO();
  io.DisplaySize = ImVec2(16, 16);
  io.DeltaTime = 1.f / 60;
  ImGui::NewFrame();
  ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2(16, 16),
                                                IM_COL32(0, 255, 0, 255));
  ImGui::Render();
  ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}
void checkExport(const wchar_t *file, unsigned width, unsigned height) {
  HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  struct ComScope {
    bool initialized;
    ~ComScope() {
      if (initialized)
        CoUninitialize();
    }
  } scope{SUCCEEDED(init)};
  ComPtr<IWICImagingFactory> f;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  good(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                        IID_PPV_ARGS(&f)),
       "WIC factory");
  good(f->CreateDecoderFromFilename(file, nullptr, GENERIC_READ,
                                    WICDecodeMetadataCacheOnLoad, &decoder),
       "decode generated export");
  good(decoder->GetFrame(0, &frame), "export frame");
  UINT w, h;
  frame->GetSize(&w, &h);
  require(w == width && h == height, "export dimensions");
  ComPtr<IWICFormatConverter> convert;
  good(f->CreateFormatConverter(&convert), "export converter");
  good(convert->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
                           WICBitmapDitherTypeNone, nullptr, 0,
                           WICBitmapPaletteTypeCustom),
       "convert export");
  std::vector<uint8_t> data(size_t(w) * h * 4);
  good(convert->CopyPixels(nullptr, w * 4, unsigned(data.size()), data.data()),
       "export pixels");
  require(data[2] >= 126 && data[2] <= 130, "export gamma pixels");
}
} // namespace
void advancedTests() {
  std::filesystem::create_directories("build/renderer-completion");
  FDirectX11 r;
  good(r.CreateHeadless(16, 16), "advanced offscreen device");
  basic(r);
  IRenderPipelineNative *native = nullptr;
  good(r.QueryInterface(RpNativeInterface, reinterpret_cast<void **>(&native)),
       "native interface query");
  require(native->GetNativeDevice() == r.GetNativeDevice() &&
              native->GetNativeContext() == r.GetNativeContext(),
          "native pointers match renderer");
  native->Release();
  for (unsigned id : {4u, 8u, 9u, 10u, 11u, 12u, 13u}) {
    unsigned long ability = 0;
    good(r.QueryDeviceAbility(id, &ability), "render capability query");
    require(ability == 1, "implemented render capability enabled");
  }
  unsigned short ramp[256], copied[256];
  for (unsigned i = 0; i < 256; ++i)
    ramp[i] = static_cast<unsigned short>(i * 128);
  good(r.SetGammaRamp(7, ramp), "gamma mask sets all channels");
  for (unsigned channel : {1u, 2u, 4u}) {
    good(r.GetGammaRamp(channel, copied), "get gamma channel");
    require(std::memcmp(ramp, copied, sizeof(ramp)) == 0,
            "gamma mask channel content");
  }
  require(r.SetGammaRamp(8, ramp) < 0, "invalid gamma mask rejected");
  r.SetGammaFunction(7, 1, 0, 1, 0);
  FRpMaterial material{};
  material.Diffuse = {1, 1, 1, 1};
  material.Ambient = {1, 1, 1, 1};
  material.Specular = {1, 1, 1, 1};
  material.Power = 8;
  r.SetMaterial(&material);
  r.SetRenderState(D3DRS_COLORVERTEX, 0);
  r.SetRenderState(D3DRS_LIGHTING, 1);
  FRpLight light{};
  light.Type = D3DLIGHT_DIRECTIONAL;
  light.Diffuse = {1, 0, 0, 1};
  light.Direction = {0, 0, -1};
  good(r.AddLight(&light), "add caller-owned light");
  quad(r);
  require(center(r)[0] == 0, "new lights disabled");
  r.SetLightEnable(&light, 1);
  quad(r);
  require(center(r)[0] > 250 && center(r)[1] == 0, "directional diffuse");
  light.Diffuse = {0, 1, 0, 1};
  good(r.UpdateLight(&light), "refresh caller light");
  quad(r);
  require(center(r)[1] > 250 && center(r)[0] == 0, "live light update");
  light.Type = D3DLIGHT_POINT;
  light.Position = {0, 0, 2};
  light.Range = 10;
  light.Attenuation0 = 1;
  r.UpdateLight(&light);
  quad(r);
  require(center(r)[1] > 140, "point attenuation");
  light.Range = .1f;
  r.UpdateLight(&light);
  quad(r);
  require(center(r)[1] == 0, "point range rejection");
  light.Type = D3DLIGHT_SPOT;
  light.Range = 10;
  light.Theta = 1.2f;
  light.Phi = 2.0f;
  light.Falloff = 1;
  r.UpdateLight(&light);
  quad(r);
  require(center(r)[1] > 100, "spot cone");
  light.Direction = {0, 0, 1};
  r.UpdateLight(&light);
  quad(r);
  require(center(r)[1] == 0, "spot outside cone");
  r.RemoveLight(&light);
  // Registration is not the per-draw active-light limit (RP9 grows its pool).
  FRpLight registered[65]{};
  for (auto &entry : registered) {
    entry.Type = D3DLIGHT_DIRECTIONAL;
    entry.Direction = {0, 0, -1};
    good(r.AddLight(&entry), "register inactive scene light");
  }
  for (unsigned i = 0; i < 64; ++i)
    good(r.SetLightEnable(&registered[i], 1),
         "enable light within active budget");
  require(r.SetLightEnable(&registered[64], 1) < 0,
          "reject active-light budget overflow");
  quad(r);
  good(r.SetLightEnable(&registered[0], 0), "disable pooled light");
  good(r.SetLightEnable(&registered[64], 1), "reuse active light budget");
  for (auto &entry : registered)
    r.RemoveLight(&entry);
  material.Emissive = {.25f, 0, 0, 1};
  r.SetMaterial(&material);
  quad(r);
  require(center(r)[0] >= 63 && center(r)[0] <= 65, "material emission");
  basic(r);
  r.SetRenderState(D3DRS_FOGENABLE, 1);
  r.SetRenderState(D3DRS_FOGVERTEXMODE, D3DFOG_LINEAR);
  r.SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_NONE);
  r.SetRenderState(D3DRS_FOGSTART, bits(0));
  r.SetRenderState(D3DRS_FOGEND, bits(1));
  r.SetRenderState(D3DRS_FOGCOLOR, 0xff0000ff);
  quad(r);
  auto color = center(r);
  require(color[0] >= 126 && color[0] <= 129 && color[2] == 255,
          "linear vertex fog");
  r.SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_EXP);
  r.SetRenderState(D3DRS_FOGDENSITY, bits(2));
  quad(r);
  color = center(r);
  require(color[0] >= 92 && color[0] <= 95, "exponential table fog");
  basic(r);
  void *red = texture(r, 0xff800000), *green = texture(r, 0xff008000);
  r.SetTextureStageTexture(0, red);
  r.SetTextureStageTexture(1, green);
  r.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  r.SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  r.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_ADD);
  r.SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  r.SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
  quad(r);
  color = center(r);
  require(color[0] == 128 && color[1] == 128 && color[2] == 0,
          "second stage current plus texture");
  r.SetPipelineState(6, 1);
  quad(r);
  color = center(r);
  require(color[0] == 128 && color[1] == 0, "stage-count slot limits stages");
  r.SetPipelineState(6, 2);
  r.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
  quad(r);
  require(center(r)[0] == 0 && center(r)[1] == 0, "second stage modulate2x");
  r.DestroyTexture(red);
  r.DestroyTexture(green);
  // Column-vector texture transform supplied by the material API.
  basic(r);
  unsigned pf = 7;
  void *stripe = nullptr;
  r.CreateTexture(2, 1, &pf, 1, 0, &stripe);
  unsigned texels[] = {0xffff0000, 0xff00ff00};
  r.SetTextureLevelData(stripe, 0, 2, 1, 8, &pf, texels, nullptr, nullptr);
  r.SetTextureStageTexture(0, stripe);
  r.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  r.SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  float texMatrix[16];
  rp11::Identity(texMatrix);
  texMatrix[0] = 0;
  texMatrix[3] = .75f;
  r.SetTextureStageTransform(0, texMatrix);
  r.SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, 2);
  quad(r);
  require(center(r)[1] == 255, "texture transform transposed correctly");
  texMatrix[3] = 1.5f;
  texMatrix[11] = 2;
  r.SetTextureStageTransform(0, texMatrix);
  r.SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, 3 | 256);
  quad(r);
  require(center(r)[1] == 255, "projected texture coordinates");
  r.DestroyTexture(stripe);
  r.SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, 0);
  // Six complete DDS cube faces; the same memory decoder/upload path as
  // LoadCubemap.
  std::vector<uint8_t> cube(128 + 24);
  auto put = [&](size_t at, unsigned value) {
    std::memcpy(cube.data() + at, &value, 4);
  };
  put(0, 0x20534444);
  put(4, 124);
  put(8, 0x100f);
  put(12, 1);
  put(16, 1);
  put(20, 4);
  put(28, 1);
  put(76, 32);
  put(80, 0x41);
  put(88, 32);
  put(92, 0xff0000);
  put(96, 0xff00);
  put(100, 0xff);
  put(104, 0xff000000);
  put(108, 0x1008);
  put(112, 0xfe00);
  unsigned faceColors[] = {0xffff0000, 0xff00ff00, 0xff0000ff,
                           0xffffff00, 0xffff00ff, 0xff00ffff};
  std::memcpy(cube.data() + 128, faceColors, 24);
  void *cubemap = nullptr;
  good(r.LoadMemory(unsigned(cube.size()), cube.data(), &cubemap),
       "DDS cube GPU upload");
  // Sample the individual 1x1 faces without interpolating across cube seams.
  r.SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
  r.SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
  r.SetTextureStageTexture(0, cubemap);
  r.SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0x20000);
  quad(r);
  color = center(r);
  require(color[0] == 255 && color[2] == 255 && color[1] == 0,
          "camera position cube texgen");
  r.SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0x30000);
  quad(r);
  color = center(r);
  require(color[1] == 255 && color[2] == 255 && color[0] == 0,
          "reflection cube texgen");
  r.DestroyTexture(cubemap);
  r.SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
  basic(r);
  r.SetRenderState(D3DRS_ZENABLE, 1);
  r.SetRenderState(D3DRS_ZWRITEENABLE, 1);
  r.SetRenderState(D3DRS_ZFUNC, D3DCMP_LESS);
  solid(r, 0xff00ff00, 6);
  solid(r, 0xffff0000, 6);
  require(center(r)[1] == 255, "equal depth rejected");
  r.SetRenderState(D3DRS_ZBIAS, 1);
  solid(r, 0xffff0000, 6);
  require(center(r)[0] == 255, "legacy depth bias pulls geometry forward");
  // Three explicit weights plus packed palette indices, as the indexed FVF
  // contract specifies.
  basic(r);
  struct Skin {
    float p[3], w[3];
    uint8_t indices[4];
    unsigned color;
  };
  Skin verts[] = {{{-1, 1, .5f}, {1, 0, 0}, {1, 0, 0, 0}, 0xffff0000},
                  {{1, 1, .5f}, {1, 0, 0}, {1, 0, 0, 0}, 0xffff0000},
                  {{1, -1, .5f}, {1, 0, 0}, {1, 0, 0, 0}, 0xffff0000},
                  {{-1, -1, .5f}, {1, 0, 0}, {1, 0, 0, 0}, 0xffff0000}};
  good(r.SetWorldN(1, Identity), "palette upload");
  r.SetRenderState(D3DRS_VERTEXBLEND, 3);
  r.SetRenderState(D3DRS_INDEXEDVERTEXBLENDENABLE, 1);
  good(r.DrawPrimitive(6, 0x104c, verts, 4, nullptr), "indexed skin draw");
  require(center(r)[0] == 255, "skinning palette identity");
  float moved[12];
  std::memcpy(moved, Identity, sizeof(moved));
  moved[9] = 4;
  r.SetWorldN(1, moved);
  r.ClearBuffers(1, nullptr);
  good(r.DrawPrimitive(6, 0x104c, verts, 4, nullptr), "translated bone draw");
  require(center(r)[0] == 0, "bone translation moves geometry");
  basic(r);
  solid(r, 0xff400000, 6);
  r.SetGammaFunction(7, 2, 0, 1, 0);
  r.SetGammaEnable(1);
  D3D11_PRIMITIVE_TOPOLOGY before, after;
  r.GetNativeContext()->IAGetPrimitiveTopology(&before);
  r.SetOverlayCallback(hostileOverlay, &r);
  good(r.FinishOffscreenFrame(), "gamma and overlay composition");
  r.GetNativeContext()->IAGetPrimitiveTopology(&after);
  require(before == after, "native overlay state restored");
  std::vector<uint8_t> final;
  good(r.ReadbackFinal(final), "final readback");
  require(final[2] >= 126 && final[2] <= 130, "gamma final pass");
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  ImGui::GetIO().LogFilename = nullptr;
  require(ImGui_ImplDX11_Init(r.GetNativeDevice(), r.GetNativeContext()),
          "ImGui DX11 initialize without window");
  r.SetOverlayCallback(imguiOverlay, nullptr);
  good(r.FinishOffscreenFrame(), "ImGui offscreen frame");
  good(r.ReadbackFinal(final), "ImGui pixel readback");
  require(final[1] == 255 && final[2] == 0,
          "actual ImGui backend draws over composed scene");
  r.SetOverlayCallback(hostileOverlay, &r);
  ImGui_ImplDX11_Shutdown();
  ImGui::DestroyContext();
  good(r.PrintScreen(nullptr, "build/renderer-completion/synthetic.png"),
       "synthetic PNG export");
  good(r.PrintScreen(nullptr, "build/renderer-completion/synthetic.bmp"),
       "synthetic BMP export");
  checkExport(L"build/renderer-completion/synthetic.png", 16, 16);
  checkExport(L"build/renderer-completion/synthetic.bmp", 16, 16);
  FRpTextureLock screen{};
  good(r.LockBuffer(&screen), "screen readback lock");
  require(screen.Width == 16 && screen.Pixels, "screen lock record");
  require(r.LockBuffer(&screen) < 0, "reject double screen lock");
  good(r.UnlockBuffer(), "screen unlock");
  good(r.ResizeOffscreen(32, 24), "offscreen resize");
  FRpRendererStats stats{};
  good(r.GetRendererStats(&stats), "native stats");
  require(stats.width == 32 && stats.height == 24 && stats.shaderVariants >= 5,
          "stats dimensions and variants");
  r.SetOverlayCallback(nullptr, nullptr);
  r.ShutdownPipeline();
  require(r.CpuTextureBytes() == 0, "advanced teardown");
  // Persist only observed keys. A missing supported key must compile once, then
  // be reused and warmed next time.
  std::string warmup = "build/renderer-completion/test-variants.txt";
  std::filesystem::remove(warmup);
  {
    FDirectX11 first;
    first.SetWarmupPath(warmup);
    good(first.CreateHeadless(16, 16), "warmup first device");
    basic(first);
    solid(first, ~0u, 6);
    unsigned n = first.CompileCount();
    solid(first, ~0u, 6);
    require(n == 1 && first.CompileCount() == n, "compile-on-miss once");
  }
  {
    FDirectX11 second;
    second.SetWarmupPath(warmup);
    good(second.CreateHeadless(16, 16), "warmup second device");
    require(second.CompileCount() == 1, "observed key warmed");
    basic(second);
    solid(second, ~0u, 6);
    require(second.CompileCount() == 1, "warm key no compile");
    quad(second);
    require(second.CompileCount() == 2, "unlisted key compiled");
    quad(second);
    require(second.CompileCount() == 2, "unlisted key reused");
  }
  {
    FDirectX11 third;
    third.SetWarmupPath(warmup);
    good(third.CreateHeadless(16, 16), "warmup third device");
    require(third.CompileCount() == 2, "miss persisted for subsequent startup");
  }
  require(dev::ParseCommand("timescale 0.5").kind ==
              dev::CommandKind::Timescale,
          "parse timescale");
  require(dev::ParseCommand("timescale 99").kind == dev::CommandKind::Invalid,
          "reject unsafe timescale");
  require(dev::ParseCommand("screenshot extra").kind ==
              dev::CommandKind::Invalid,
          "reject command extra arguments");
  require(dev::CaptureMessage(true, WM_KEYDOWN, 'W', 0) &&
              !dev::CaptureMessage(false, WM_KEYDOWN, 'W', 0),
          "overlay keyboard gate");
  require(!dev::CaptureMessage(true, WM_SYSKEYDOWN, VK_TAB, 0) &&
              !dev::CaptureMessage(true, WM_SYSKEYDOWN, VK_F4, 0),
          "OS shortcuts preserved");
  require(!dev::CaptureMessage(true, WM_ACTIVATEAPP, 0, 0) &&
              dev::CaptureMessage(true, WM_MOUSEWHEEL, 0, 0),
          "focus messages pass and mouse captured");
  std::cout
      << "Advanced renderer checks passed: "
         "lighting/fog/stages/skinning/gamma/export/resize/state/warmup.\n";
}
