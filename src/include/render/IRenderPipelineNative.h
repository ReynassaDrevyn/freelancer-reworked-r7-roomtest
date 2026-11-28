#pragma once
#include "dacom.h"
#include <cstdint>
struct ID3D11Device;
struct ID3D11DeviceContext;
// Optional M12 interface. RP8 and RP9 do not expose it. Native pointers are
// borrowed until ShutdownPipeline; consumers must release resources before it.
inline constexpr char RpNativeInterface[] = "Reworked_IRenderPipelineNative_1";
struct FRpRendererStats {
  std::uint64_t drawCalls, textureBytes, retainedCpuBytes;
  unsigned shaderVariants, shaderCompiles, width, height;
  double warmupMilliseconds;
};
using RpOverlayCallback = void (*)(void *user);
struct IRenderPipelineNative : IDAComponent {
  virtual ID3D11Device *DACOM_API GetNativeDevice() = 0;
  virtual ID3D11DeviceContext *DACOM_API GetNativeContext() = 0;
  // Called after gamma/scene composition and before Present. Native GPU state
  // is isolated/restored. Callback must not reenter IRenderPipeline or Present.
  virtual void DACOM_API SetOverlayCallback(RpOverlayCallback callback,
                                            void *user) = 0;
  virtual GENRESULT DACOM_API GetRendererStats(FRpRendererStats *out) = 0;
};
