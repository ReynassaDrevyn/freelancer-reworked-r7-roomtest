#pragma once
// RP11 carries forward RP9's named state/cache and DACOM interface contracts.
// D3D9 device operations are replaced by D3D11 resources and FFP shaders.
#include "FixedFunction.h"
#include "Geometry.h"
#include "ImageCodec.h"
#include "GpuQueriesD3D11.h"
#include "OwnedResource.h"
#include "analyzer_memory.h"
#include <dxgi1_4.h>
#include "render/IRenderPipelineNative.h"
#include <array>
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
struct Rp11Mode {
  int Adapter, Index, Width, Height, Format, ZBits, StencilBits, Interval,
      BufferCount;
  uint8_t Extra, Fullscreen, Reserved[2];
};
struct Rp11AggDesc {
  unsigned long Size;
  const char *Name;
  IDAComponent *Outer;
  IDAComponent **Inner;
  const char *Section;
};
struct Rp11Texture {
  unsigned width = 0, height = 0, mips = 1, faces = 1, pf = 7;
  rp11::OwnedResource<ID3D11Texture2D> gpu;
  rp11::OwnedResource<ID3D11ShaderResourceView> view;
  std::map<unsigned, std::vector<uint8_t>> shadows;
  std::set<unsigned> locks;
};
struct Rp11Buffer {
  unsigned fvf = 0, count = 0, stride = 0, flags = 0, cursor = 0;
  unsigned lockStart = 0;
  bool locked = false;
  std::vector<uint8_t> data;
  analyzer::AllocationOwner allocation{analyzer::MemoryOwner::Rp11Cpu};
};
struct Rp11Program {
  rp11::OwnedResource<ID3D11VertexShader> vs;
  rp11::OwnedResource<ID3D11PixelShader> ps;
  rp11::OwnedResource<ID3D11InputLayout> layout;
};
struct Rp11Ring {
  rp11::OwnedResource<ID3D11Buffer> gpu;
  unsigned capacity = 0, cursor = 0;
};
class FDirectX11 final : public IRenderPipeline,
                         public IVertexBufferManager,
                         public IRPDraw,
                         public IRPIndexBuffer,
                         public IRPVertexBuffer,
                         public IGammaControl,
                         public IRPTexture,
                         public IAggregateComponent,
                         public IRenderPipelineNative {
  analyzer::RenderTotals metrics{}; // outlives all accounted resource owners
  analyzer::RendererDetail detail{};
  ComPtr<IDXGIAdapter3> budgetAdapter;
  uint64_t nextBudgetQpc=0;
  void PublishDetail(bool sample=true);
public:
  struct InnerUnknown final : IDAComponent {
    FDirectX11 *owner;
    unsigned long refs = 1;
    explicit InnerUnknown(FDirectX11 *o) : owner(o) {}
    GENRESULT DACOM_API QueryInterface(const char *, void **) override;
    unsigned long DACOM_API AddRef() override;
    unsigned long DACOM_API Release() override;
  };
  InnerUnknown inner{this};
  IDAComponent *outer = &inner;
  std::string section = "RenderPipeline";
  FDirectX11();
  ~FDirectX11();
  GENRESULT QueryLocal(const char *, void **);
  GENRESULT DACOM_API QueryInterface(const char *, void **) override;
  unsigned long DACOM_API AddRef() override;
  unsigned long DACOM_API Release() override;
  GENRESULT DACOM_API Initialize() override;
  GENRESULT DACOM_API Startup(const char *SectionName) override;
  GENRESULT DACOM_API ShutdownPipeline() override;
  GENRESULT DACOM_API SetPipelineState(int Id, int Value) override;
  GENRESULT DACOM_API GetPipelineState(int Id, int *Out) override;
  GENRESULT DACOM_API GetDeviceInfo(void *Out520) override;
  GENRESULT DACOM_API QueryDeviceAbility(unsigned int Index,
                                         unsigned long *Out) override;
  GENRESULT DACOM_API GetDisplayModeCount(unsigned int *Out) override;
  GENRESULT DACOM_API GetDisplayModeEnum(unsigned int Index,
                                         void *Out) override;
  GENRESULT DACOM_API SelectMode(int *Mode, unsigned int *OutIndex) override;
  GENRESULT DACOM_API CreateBuffers(HWND Hwnd, int *Mode,
                                    int *OutMode) override;
  GENRESULT DACOM_API GetModeBlob(void *OutAdapter,
                                  void *OutMode10Dwords) override;
  GENRESULT DACOM_API DestroyGpuResources() override;
  GENRESULT DACOM_API ClearBuffers(unsigned long Flags,
                                   const void *Rects) override;
  GENRESULT DACOM_API SwapBuffers() override;
  GENRESULT DACOM_API LockBuffer(void *Out) override;
  GENRESULT DACOM_API UnlockBuffer() override;
  GENRESULT DACOM_API GetBufferInterface(void *Out, void *Unused) override;
  GENRESULT DACOM_API GetDeviceStats(void *Out) override;
  GENRESULT DACOM_API SetViewportRect(int X, int Y, int W, int H) override;
  GENRESULT DACOM_API GetViewportRect(int *OutX, int *OutY, int *OutW,
                                      int *OutH) override;
  GENRESULT DACOM_API SetDepthRange(float MinZ, float MaxZ) override;
  GENRESULT DACOM_API GetDepthRange(float *OutMinZ, float *OutMaxZ) override;
  GENRESULT DACOM_API SetWindow(HWND Hwnd, int X, int Y, int W, int H) override;
  GENRESULT DACOM_API GetWindow(HWND *OutHwnd, int *OutLeft, int *OutRight,
                                int *OutW, int *OutH) override;
  GENRESULT DACOM_API SetWorld(const float *M12) override;
  GENRESULT DACOM_API GetWorld(float *Out12) override;
  GENRESULT DACOM_API SetView(const float *M12) override;
  GENRESULT DACOM_API GetView(float *Out12) override;
  GENRESULT DACOM_API SetModelview(const float *M12) override;
  GENRESULT DACOM_API GetModelview(float *Out12) override;
  GENRESULT DACOM_API SetProjection(const float *M16) override;
  GENRESULT DACOM_API GetProjection(float *Out16) override;
  GENRESULT DACOM_API SetLookat(float EyeX, float EyeY, float EyeZ, float AtX,
                                float AtY, float AtZ, float UpX, float UpY,
                                float UpZ) override;
  GENRESULT DACOM_API SetOrtho(float Left, float Right, float Bottom, float Top,
                               float NearPlane, float FarPlane) override;
  GENRESULT DACOM_API SetPerspective(float FovDeg, float Aspect,
                                     float NearPlane, float FarPlane) override;
  GENRESULT DACOM_API SetLight(void *Handle, const FRpLight *Light) override;
  GENRESULT DACOM_API DestroyLight(void *Handle) override;
  GENRESULT DACOM_API GetLight(void *Handle, FRpLight *OutLight) override;
  GENRESULT DACOM_API SetLightEnable(void *Handle, int Enable) override;
  GENRESULT DACOM_API GetLightEnable(void *Handle, int *OutEnable) override;
  GENRESULT DACOM_API SetMaterial(const FRpMaterial *Material) override;
  GENRESULT DACOM_API GetMaterial(FRpMaterial *Material) override;
  GENRESULT DACOM_API CreateTexture(int Width, int Height, unsigned int *Format,
                                    unsigned int Levels, unsigned int Flags,
                                    void **OutHandle) override;
  GENRESULT DACOM_API DestroyTexture(void *Handle) override;
  GENRESULT DACOM_API IsTexture(void *Handle) override;
  GENRESULT DACOM_API LockTexture(void *Handle, int Level, void *Out) override;
  GENRESULT DACOM_API UnlockTexture(void *Handle, int Level) override;
  GENRESULT DACOM_API GetTextureFormat(void *Handle, int *OutFormat) override;
  GENRESULT DACOM_API GetTextureDim(void *Handle, unsigned int *OutW,
                                    unsigned int *OutH,
                                    int *OutLevels) override;
  GENRESULT DACOM_API GetTextureInterface(void *Handle, void *UnusedA,
                                          void *UnusedB) override;
  GENRESULT DACOM_API SetTextureLevelData(void *Handle, int Level, int SrcW,
                                          int SrcH, unsigned int Pitch,
                                          unsigned int *SrcFormat,
                                          const void *Pixels, void *A,
                                          void *B) override;
  GENRESULT DACOM_API BlitTexture(void *DstHandle, int DstLevel,
                                  void *SrcHandle, int SrcLevel) override;
  GENRESULT DACOM_API SetRenderTarget(void *Handle, void *UnusedA,
                                      void *UnusedB) override;
  GENRESULT DACOM_API GetRenderTarget(void *Handle) override;
  GENRESULT DACOM_API BeginScene() override;
  GENRESULT DACOM_API EndScene() override;
  GENRESULT DACOM_API ResetRenderStatesToDefaults() override;
  GENRESULT DACOM_API SetRenderState(D3DRENDERSTATETYPE State,
                                     int Value) override;
  GENRESULT DACOM_API GetRenderState(D3DRENDERSTATETYPE State,
                                     int *Out) override;
  GENRESULT DACOM_API SetTextureStageState(int Stage, int Type,
                                           int Value) override;
  GENRESULT DACOM_API GetTextureStageState(int Stage, int Type,
                                           int *Out) override;
  GENRESULT DACOM_API SetTextureStageTransform(int Stage,
                                               const float *Matrix16) override;
  GENRESULT DACOM_API GetTextureStageTransform(int Stage,
                                               float *OutMatrix16) override;
  GENRESULT DACOM_API SetTextureStageTexture(int Stage, void *Handle) override;
  GENRESULT DACOM_API GetTextureStageTexture(int Stage,
                                             void **OutHandle) override;
  GENRESULT DACOM_API VerifyState() override;
  GENRESULT DACOM_API DrawPrimitive(unsigned long Prim, unsigned int Fvf,
                                    const void *Verts, unsigned int Count,
                                    void *Unused) override;
  GENRESULT DACOM_API DrawIndexedPrimitiveUp(
      unsigned long Prim, unsigned int Fvf, const void *Verts,
      unsigned int VertCount, const void *Indices, unsigned int IndexCount,
      unsigned long Unused) override;
  GENRESULT DACOM_API DrawPrimitiveVb(unsigned long Prim, void *Vb,
                                      unsigned int StartVertex,
                                      unsigned int Count,
                                      void *Unused) override;
  GENRESULT DACOM_API DrawIndexedPrimitiveVb(unsigned long Prim, void *Vb,
                                             unsigned int BaseVertex,
                                             unsigned int NumVerts,
                                             const void *Indices,
                                             unsigned int IndexCount,
                                             unsigned long Unused) override;
  GENRESULT DACOM_API AddLight(void *Handle) override;
  GENRESULT DACOM_API RemoveLight(void *Handle) override;
  GENRESULT DACOM_API UpdateLight(void *Handle) override;
  GENRESULT DACOM_API SetWorldN(int WorldIndex, const float *M12) override;
  GENRESULT DACOM_API VbMgrInit(void *A, void *B, void *C, void *D) override;
  GENRESULT DACOM_API VbMgrReleaseAll() override;
  GENRESULT DACOM_API LockVertexMemory(unsigned int Fvf, unsigned int Count,
                                       FVertexMemoryLock *Out) override;
  GENRESULT DACOM_API UnlockVertexMemory(FVertexMemoryLock *Out) override;
  GENRESULT DACOM_API UnsupportedManagerOperation() override;
  GENRESULT DACOM_API CopyVertexData(void *Dest, unsigned int Fvf,
                                     const FRpVertexSrcDesc *Source,
                                     unsigned int StartVertex,
                                     unsigned int Count) override;
  GENRESULT DACOM_API DrawIndexedPrimitive(unsigned long Prim,
                                           unsigned int MinIndex,
                                           unsigned int NumVertices,
                                           unsigned int StartIndex,
                                           unsigned int Count) override;
  GENRESULT DACOM_API CreateIb(unsigned int Count, unsigned int **Out,
                               unsigned int Flags) override;
  GENRESULT DACOM_API DestroyIb(void **Handle) override;
  GENRESULT DACOM_API ResizeIb(void *Handle, unsigned int Count) override;
  GENRESULT DACOM_API CopyIndices(void *Handle, unsigned int *OutOffset,
                                  const unsigned short *SrcData,
                                  unsigned int Count) override;
  GENRESULT DACOM_API LockIb(void *Handle, unsigned int *Offset, void **Out,
                             unsigned int Count) override;
  GENRESULT DACOM_API UnlockIb(void *Handle) override;
  GENRESULT DACOM_API SelectIb(void *Handle, unsigned int BaseVertexIndex,
                               unsigned int Unused3,
                               unsigned int Unused4) override;
  GENRESULT DACOM_API GetIbCapacity(void *Handle,
                                    unsigned int *OutCapacity) override;
  GENRESULT DACOM_API IsIbValid(void *Handle) override;
  GENRESULT DACOM_API CreateVb(unsigned int Fvf, unsigned int Count,
                               unsigned int **Out, unsigned int Flags) override;
  GENRESULT DACOM_API DestroyVb(void **Handle) override;
  GENRESULT DACOM_API ResizeVb(void *Handle, unsigned int Fvf,
                               unsigned int Count) override;
  GENRESULT DACOM_API CopyVertices(void *Handle, unsigned int *OutOffset,
                                   const FRpVertexSrcDesc *SrcData,
                                   unsigned int StartVertex,
                                   unsigned int Count) override;
  GENRESULT DACOM_API LockVb(void *Handle, unsigned int *Offset, void **Out,
                             unsigned int Count) override;
  GENRESULT DACOM_API UnlockVb(void *Handle) override;
  GENRESULT DACOM_API UnsupportedVertexBufferOperation(void *Handle) override;
  GENRESULT DACOM_API SelectVb(void *Handle) override;
  GENRESULT DACOM_API GetVbInfo(void *Handle, unsigned int *OutFvf,
                                unsigned int *OutCount) override;
  GENRESULT DACOM_API IsVbValid(void *Handle) override;
  GENRESULT DACOM_API SetGammaFunction(unsigned int ChannelMask, float Gamma,
                                       float Brightness, float Contrast,
                                       float Bias) override;
  GENRESULT DACOM_API SetGammaRamp(unsigned int ChannelMask,
                                   const unsigned short *RampData) override;
  GENRESULT DACOM_API GetGammaRamp(unsigned int Channel,
                                   unsigned short *OutRamp) override;
  GENRESULT DACOM_API SetGammaEnable(unsigned char Enable) override;
  GENRESULT DACOM_API GetGammaEnable() override;
  GENRESULT DACOM_API PrintScreen(void *ParentFileSystem,
                                  const char *FileName) override;
  GENRESULT DACOM_API LoadTexture(IFileSystem *FileSystem, const char *FileName,
                                  void **OutHandle) override;
  GENRESULT DACOM_API LoadSurfaceData(void *Handle, int Level,
                                      unsigned int SrcSize,
                                      const void *SrcData) override;
  GENRESULT DACOM_API GetImageInfo(FRpImageInfo *Info, unsigned int SrcSize,
                                   const void *SrcData) override;
  GENRESULT DACOM_API LoadCubemap(IFileSystem *FileSystem, const char *FileName,
                                  void **OutHandle) override;
  // Offline component harness: WARP device + offscreen target, no HWND or
  // presentation.
  HRESULT CreateHeadless(unsigned width, unsigned height);
  HRESULT Readback(std::vector<uint8_t> &pixels);
  size_t CpuTextureBytes() const;
  void SetWarmupPath(const std::string &path) { warmupPath = path; }
  HRESULT Warmup();
  unsigned CompileCount() const { return compileCount; }
  size_t VariantCount() const { return programs.size(); }
  double WarmupMilliseconds() const { return warmupMs; }
  ID3D11Device *DACOM_API GetNativeDevice() override { return device.Get(); }
  ID3D11DeviceContext *DACOM_API GetNativeContext() override {
    return context.Get();
  }
  void DACOM_API SetOverlayCallback(RpOverlayCallback callback,
                                    void *user) override {
    overlayCallback = callback;
    overlayUser = user;
  }
  GENRESULT DACOM_API GetRendererStats(FRpRendererStats *out) override;
  HRESULT FinishOffscreenFrame();
  HRESULT ReadbackFinal(std::vector<uint8_t> &pixels);
  HRESULT ResizeOffscreen(unsigned width, unsigned height);
  HRESULT LoadMemory(unsigned size, const void *bytes, void **out);

private:
  struct GpuTiming {
    rp11::gpu::D3D11Driver driver;
    rp11::gpu::AnalyzerSink sink;
    rp11::gpu::QueryRing ring;
    GpuTiming(ID3D11Device* d, ID3D11DeviceContext* c, const analyzer::GpuStatus& previous)
        : driver(d,c),ring(driver,sink,previous) {}
  };
  std::optional<GpuTiming> gpuTiming;
  analyzer::GpuStatus gpuPreviousStatus{};
  uint64_t gpuGeneration=0;
  bool gpuFrameAttempted=false, gpuSceneOpen=false;
  void BeginGpuFrame(bool scene);
  void CancelGpuFrame();
  void ResetGpuTiming();
  ComPtr<IDXGIFactory2> factory;
  ComPtr<IDXGIAdapter1> adapter;
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
  ComPtr<IDXGISwapChain1> swap;
  rp11::OwnedResource<ID3D11Texture2D> target, depth;
  rp11::OwnedResource<ID3D11RenderTargetView> targetView;
  rp11::OwnedResource<ID3D11ShaderResourceView> targetResource;
  rp11::OwnedResource<ID3D11Texture2D> presentTarget;
  rp11::OwnedResource<ID3D11RenderTargetView> presentView;
  ComPtr<ID3D11DeviceContext1> context1;
  ComPtr<ID3DDeviceContextState> auxiliaryState;
  rp11::OwnedResource<ID3D11VertexShader> gammaVs;
  rp11::OwnedResource<ID3D11PixelShader> gammaPs;
  rp11::OwnedResource<ID3D11Texture1D> gammaTexture;
  rp11::OwnedResource<ID3D11ShaderResourceView> gammaResource;
  RpOverlayCallback overlayCallback = nullptr;
  void *overlayUser = nullptr;
  std::vector<uint8_t> lockedScreen;
  bool screenLocked = false;
  std::uint64_t drawCalls = 0;
  LONG_PTR windowedStyle = 0, windowedExStyle = 0;
  RECT savedWindowRect{};
  bool wasBorderless = false;
  rp11::OwnedResource<ID3D11DepthStencilView> depthView;
  rp11::OwnedResource<ID3D11Buffer> constantBuffer;
  Rp11Constants uploadedConstants{};
  bool hasUploadedConstants = false;
  Rp11Ring vertices, indices;
  std::vector<DXGI_MODE_DESC> displayModes;
  DXGI_ADAPTER_DESC1 adapterDesc{};
  Rp11Mode mode{};
  D3D11_VIEWPORT viewport{};
  HWND window = nullptr;
  RECT windowRect{};
  std::array<unsigned, 256> render{}, defaults{};
  bool defaultsReady = false;
  std::array<unsigned, 15> pipeline{};
  std::array<unsigned long, 21> abilities{};
  std::array<std::array<unsigned, 29>, 8> stages{};
  std::array<Rp11Texture *, 8> bound{};
  float texMatrices[8][16]{};
  float world[16], view[16], projection[16];
  float bones[256][16]{};
  float world12[12]{}, view12[12]{};
  FRpMaterial material{};
  std::map<void *, FRpLight> lights;
  std::map<void *, const FRpLight *> lightSources;
  std::set<void *> lightDirty;
  std::map<void *, bool> lightEnabled;
  std::set<Rp11Texture *> textures;
  std::set<Rp11Buffer *> vbs, ibs;
  std::map<unsigned, Rp11Buffer *> pools;
  Rp11Buffer scratchIb;
  Rp11Buffer *selectedVb = nullptr;
  Rp11Buffer *currentPool = nullptr;
  Rp11Buffer *selectedIb = nullptr;
  unsigned baseVertex = 0;
  std::map<Rp11ShaderKey, Rp11Program> programs;
  std::string warmupPath;
  std::set<Rp11ShaderKey> recordedKeys;
  unsigned compileCount = 0;
  double warmupMs = 0;
  bool warming = false;
  std::map<std::string, rp11::OwnedResource<ID3D11BlendState>> blends;
  std::map<std::string, rp11::OwnedResource<ID3D11DepthStencilState>> depths;
  std::map<std::string, rp11::OwnedResource<ID3D11RasterizerState>> rasters;
  std::map<std::string, rp11::OwnedResource<ID3D11SamplerState>> samplers;
  unsigned short gamma[3][256]{};
  bool gammaEnabled = false;
  std::set<std::string> reported;
  HRESULT CreateDevice(bool warp);
  HRESULT CreateTargets(unsigned width, unsigned height, bool offscreen);
  HRESULT InitializePresentation();
  HRESULT ComposeFrame(bool overlay);
  HRESULT ReadSurface(ID3D11Texture2D *surface, std::vector<uint8_t> &pixels);
  HRESULT Program(Rp11ShaderKey key, Rp11Program *&program);
  Rp11ShaderKey ShaderKey(unsigned fvf) const;
  void FillConstants(Rp11Constants &constants);
  HRESULT Flush(unsigned fvf);
  HRESULT UploadRing(Rp11Ring &, unsigned bind, const void *, unsigned bytes,
                     unsigned &offset);
  GENRESULT Draw(unsigned prim, unsigned fvf, const void *,
                 unsigned vertexCount, const uint16_t *, unsigned indexCount);
  HRESULT NewTexture(unsigned w, unsigned h, unsigned pf, unsigned mips,
                     unsigned faces, Rp11Texture *&out);
  HRESULT Upload(Rp11Texture &, unsigned sub, const void *, unsigned pitch,
                 unsigned sourcePf, const uint8_t *palette = nullptr);
  HRESULT Shadow(Rp11Texture &, unsigned sub);
  HRESULT LoadImage(const rp11::Image &, void **);
  GENRESULT LoadFile(IFileSystem *, const char *, void **, bool cube);
  Rp11Texture *Texture(void *h) const;
  Rp11Buffer *Vb(void *h) const;
  Rp11Buffer *Ib(void *h);
  GENRESULT Deferred(const char *feature);
  void Log(const char *message, HRESULT hr = 0);
};
