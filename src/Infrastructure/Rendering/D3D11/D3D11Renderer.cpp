#include "TheStars/D3D11/D3D11Renderer.h"

#include "ClassicShaders.h"
#include "D3D11GpuTimer.h"
#include "D3D11RenderStateScope.h"
#include "D3D11ResourceFactory.h"
#include "SoftHdrShaders.h"
#include "StarSplatShaders.h"

#include "Core/Rendering/CoordinateTransform.h"
#include "Core/Rendering/StarProjection.h"
#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/SettingDescriptor.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <cmath>
#include <limits>
#include <new>
#include <numbers>
#include <utility>
#include <vector>

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

struct GpuStarData
{
    std::uint32_t SourceId;
    float DistancePc;
    std::uint32_t SpectralType;
    std::uint32_t Flags;
    float Direction[3];
    float ApparentMagnitude;
    float Color[3];
    float TemperatureK;
};

static_assert(sizeof(GpuStarData) == 48, "GpuStarData must be 48 bytes");
static_assert(offsetof(GpuStarData, SourceId) == 0);
static_assert(offsetof(GpuStarData, DistancePc) == 4);
static_assert(offsetof(GpuStarData, SpectralType) == 8);
static_assert(offsetof(GpuStarData, Flags) == 12);
static_assert(offsetof(GpuStarData, Direction) == 16);
static_assert(offsetof(GpuStarData, ApparentMagnitude) == 28);
static_assert(offsetof(GpuStarData, Color) == 32);
static_assert(offsetof(GpuStarData, TemperatureK) == 44);

struct alignas(16) StarSplatConstantsData
{
    float CameraRight[3];
    float Pad0;
    float CameraUp[3];
    float Pad1;
    float CameraForward[3];
    float Pad2;
    float VerticalFovRadians;
    float AspectRatio;
    float TargetSize[2];
    float Exposure;
    std::int32_t StarSizeMode;
    float AngularSigmaArcmin;
    float LegacyPixelSigma;
    float RotationX;
    float RotationY;
    float RotationZ;
    std::uint32_t CatalogCount;
};

static_assert(sizeof(StarSplatConstantsData) == 96, "StarSplatConstants must be 96 bytes");
static_assert(alignof(StarSplatConstantsData) == 16, "StarSplatConstants must be 16-byte aligned");
static_assert(offsetof(StarSplatConstantsData, CameraRight) == 0);
static_assert(offsetof(StarSplatConstantsData, CameraUp) == 16);
static_assert(offsetof(StarSplatConstantsData, CameraForward) == 32);
static_assert(offsetof(StarSplatConstantsData, VerticalFovRadians) == 48);
static_assert(offsetof(StarSplatConstantsData, AspectRatio) == 52);
static_assert(offsetof(StarSplatConstantsData, TargetSize) == 56);
static_assert(offsetof(StarSplatConstantsData, Exposure) == 64);
static_assert(offsetof(StarSplatConstantsData, StarSizeMode) == 68);
static_assert(offsetof(StarSplatConstantsData, AngularSigmaArcmin) == 72);
static_assert(offsetof(StarSplatConstantsData, LegacyPixelSigma) == 76);
static_assert(offsetof(StarSplatConstantsData, RotationX) == 80);
static_assert(offsetof(StarSplatConstantsData, CatalogCount) == 92);

struct UintBufferResources
{
    ComPtr<ID3D11Buffer> Buffer;
    ComPtr<ID3D11UnorderedAccessView> Uav;
};

struct OrderedCompactionResources
{
    UintBufferResources Visibility;
    UintBufferResources LocalPrefixes;
    UintBufferResources BlockTotals;
    UintBufferResources VisibleIndices;
    UintBufferResources IndirectArgs;
    ComPtr<ID3D11ShaderResourceView> VisibleIndicesSrv;
};

struct alignas(16) ClassicCompositeConstantsData
{
    float ScreenSize[2];
    float InvScreenSize[2];
    float BloomThreshold;
    float BloomIntensity;
    float ExtinctionPreview;
    float DimmingPreview;
    std::int32_t EnableTonemapping;
    std::int32_t OutputSrgb;
    float ReservedPad[2];
};

static_assert(sizeof(ClassicCompositeConstantsData) == 48, "ClassicCompositeConstants must be 48 bytes");
static_assert(alignof(ClassicCompositeConstantsData) == 16, "ClassicCompositeConstants must be 16-byte aligned");
static_assert(offsetof(ClassicCompositeConstantsData, ScreenSize) == 0);
static_assert(offsetof(ClassicCompositeConstantsData, InvScreenSize) == 8);
static_assert(offsetof(ClassicCompositeConstantsData, BloomThreshold) == 16);
static_assert(offsetof(ClassicCompositeConstantsData, BloomIntensity) == 20);
static_assert(offsetof(ClassicCompositeConstantsData, ExtinctionPreview) == 24);
static_assert(offsetof(ClassicCompositeConstantsData, DimmingPreview) == 28);
static_assert(offsetof(ClassicCompositeConstantsData, EnableTonemapping) == 32);
static_assert(offsetof(ClassicCompositeConstantsData, OutputSrgb) == 36);
static_assert(offsetof(ClassicCompositeConstantsData, ReservedPad) == 40);

struct alignas(16) SoftPrefilterConstantsData
{
    float SourceSize[2];
    float InvSourceSize[2];
    float BloomThreshold;
    float BloomKnee;
    float OutputSize[2];
    float InvOutputSize[2];
    float ReservedPad[2];
};

static_assert(sizeof(SoftPrefilterConstantsData) == 48, "SoftPrefilterConstants must be 48 bytes");
static_assert(alignof(SoftPrefilterConstantsData) == 16, "SoftPrefilterConstants must be 16-byte aligned");
static_assert(offsetof(SoftPrefilterConstantsData, SourceSize) == 0);
static_assert(offsetof(SoftPrefilterConstantsData, InvSourceSize) == 8);
static_assert(offsetof(SoftPrefilterConstantsData, BloomThreshold) == 16);
static_assert(offsetof(SoftPrefilterConstantsData, BloomKnee) == 20);
static_assert(offsetof(SoftPrefilterConstantsData, OutputSize) == 24);
static_assert(offsetof(SoftPrefilterConstantsData, InvOutputSize) == 32);
static_assert(offsetof(SoftPrefilterConstantsData, ReservedPad) == 40);

struct alignas(16) SoftBlurConstantsData
{
    float TexelSize[2];
    float BloomSpread;
    float Pad;
};

static_assert(sizeof(SoftBlurConstantsData) == 16, "SoftBlurConstants must be 16 bytes");
static_assert(alignof(SoftBlurConstantsData) == 16, "SoftBlurConstants must be 16-byte aligned");
static_assert(offsetof(SoftBlurConstantsData, TexelSize) == 0);
static_assert(offsetof(SoftBlurConstantsData, BloomSpread) == 8);
static_assert(offsetof(SoftBlurConstantsData, Pad) == 12);

constexpr float kSoftBloomKnee = 0.65F;
constexpr float kSoftSpreadScale = 0.65F;

Error MakeInvalidInputError(const char* field, const char* message)
{
    Error error(ErrorCode::InvalidInput, message);
    error.Field = field;
    return error;
}

Error MakeHResultError(HRESULT hr, const char* field, const char* message, bool forceDeviceRemoved = false)
{
    const bool removed = forceDeviceRemoved || hr == DXGI_ERROR_DEVICE_REMOVED
        || hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_HUNG;
    Error error(
        removed ? ErrorCode::DeviceRemoved : ErrorCode::RenderInitializationFailed,
        message);
    error.Field = field;
    error.PlatformCode = static_cast<std::int64_t>(hr);
    return error;
}

Error MakeDeviceLostLatchedError(long platformCode)
{
    Error error(ErrorCode::DeviceRemoved, "D3D11 renderer is in device-removed state; caller must recreate it");
    error.Field = "device";
    error.PlatformCode = static_cast<std::int64_t>(platformCode);
    return error;
}

Result<ComPtr<ID3D11UnorderedAccessView>> CreateCounterlessUav(
    ID3D11Device* device,
    ID3D11Buffer* buffer,
    std::uint32_t elementCount,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    D3D11_UNORDERED_ACCESS_VIEW_DESC desc{};
    desc.Format = DXGI_FORMAT_UNKNOWN;
    desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    desc.Buffer.NumElements = elementCount;
    return D3D11ResourceFactory::CreateUnorderedAccessView(device, buffer, &desc, stageName, faultContext);
}

Result<UintBufferResources> CreateUintBufferResources(
    ID3D11Device* device,
    std::uint32_t elementCount,
    const char* stageName,
    D3D11FaultContext* faultContext)
{
    auto bufferResult = D3D11ResourceFactory::CreateStructuredBuffer(
        device, sizeof(std::uint32_t), elementCount, true, nullptr, stageName, faultContext);
    if (bufferResult.HasError())
    {
        return Result<UintBufferResources>::Failure(bufferResult.Error());
    }

    UintBufferResources resources;
    resources.Buffer = std::move(bufferResult).Value();
    auto uavResult = CreateCounterlessUav(device, resources.Buffer.Get(), elementCount, stageName, faultContext);
    if (uavResult.HasError())
    {
        return Result<UintBufferResources>::Failure(uavResult.Error());
    }
    resources.Uav = std::move(uavResult).Value();
    return Result<UintBufferResources>::Success(std::move(resources));
}

Result<OrderedCompactionResources> CreateOrderedCompactionResources(
    ID3D11Device* device,
    std::uint32_t catalogCount,
    D3D11FaultContext* faultContext)
{
    OrderedCompactionResources resources;
    const std::uint32_t blockCount = catalogCount / 256U + (catalogCount % 256U != 0U ? 1U : 0U);

    auto visibility = CreateUintBufferResources(device, catalogCount, "catalog.visibility", faultContext);
    if (visibility.HasError()) return Result<OrderedCompactionResources>::Failure(visibility.Error());
    resources.Visibility = std::move(visibility).Value();

    auto prefixes = CreateUintBufferResources(device, catalogCount, "catalog.localPrefixes", faultContext);
    if (prefixes.HasError()) return Result<OrderedCompactionResources>::Failure(prefixes.Error());
    resources.LocalPrefixes = std::move(prefixes).Value();

    auto totals = CreateUintBufferResources(device, blockCount, "catalog.blockTotals", faultContext);
    if (totals.HasError()) return Result<OrderedCompactionResources>::Failure(totals.Error());
    resources.BlockTotals = std::move(totals).Value();

    auto indices = CreateUintBufferResources(device, catalogCount, "catalog.visibleIndices", faultContext);
    if (indices.HasError()) return Result<OrderedCompactionResources>::Failure(indices.Error());
    resources.VisibleIndices = std::move(indices).Value();

    auto indicesSrv = D3D11ResourceFactory::CreateShaderResourceView(
        device, resources.VisibleIndices.Buffer.Get(), nullptr, "catalog.visibleIndicesSrv", faultContext);
    if (indicesSrv.HasError()) return Result<OrderedCompactionResources>::Failure(indicesSrv.Error());
    resources.VisibleIndicesSrv = std::move(indicesSrv).Value();

    const std::uint32_t initialArgs[4] = {4U, 0U, 0U, 0U};
    D3D11_BUFFER_DESC indirectDesc{};
    indirectDesc.ByteWidth = sizeof(initialArgs);
    indirectDesc.Usage = D3D11_USAGE_DEFAULT;
    indirectDesc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    indirectDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS | D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
    D3D11_SUBRESOURCE_DATA indirectData{};
    indirectData.pSysMem = initialArgs;
    auto indirect = D3D11ResourceFactory::CreateBuffer(
        device, indirectDesc, &indirectData, "catalog.indirectArgs", faultContext);
    if (indirect.HasError()) return Result<OrderedCompactionResources>::Failure(indirect.Error());
    resources.IndirectArgs.Buffer = std::move(indirect).Value();

    D3D11_UNORDERED_ACCESS_VIEW_DESC indirectUavDesc{};
    indirectUavDesc.Format = DXGI_FORMAT_R32_TYPELESS;
    indirectUavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    indirectUavDesc.Buffer.NumElements = 4U;
    indirectUavDesc.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
    auto indirectUav = D3D11ResourceFactory::CreateUnorderedAccessView(
        device, resources.IndirectArgs.Buffer.Get(), &indirectUavDesc, "catalog.indirectArgsUav", faultContext);
    if (indirectUav.HasError()) return Result<OrderedCompactionResources>::Failure(indirectUav.Error());
    resources.IndirectArgs.Uav = std::move(indirectUav).Value();

    return Result<OrderedCompactionResources>::Success(std::move(resources));
}

Result<None> MakeInvalidSettingsResult(const char* field, const char* message)
{
    Error error(ErrorCode::InvalidSettings, message);
    error.Field = field;
    return Result<None>::Failure(std::move(error));
}

Result<None> UploadConstantBuffer(
    ID3D11DeviceContext* context,
    ID3D11Buffer* buffer,
    const void* data,
    std::size_t byteCount,
    const char* stageField,
    D3D11FaultContext* faultContext = nullptr)
{
    if (faultContext != nullptr)
    {
        ++faultContext->CbMapCalls;
        if (faultContext->CbMapFailOnCall != 0U && faultContext->CbMapCalls == faultContext->CbMapFailOnCall)
        {
            const HRESULT faultHr = static_cast<HRESULT>(faultContext->CbMapFailureHresult);
            return Result<None>::Failure(MakeHResultError(
                faultHr, stageField, "Simulated constant buffer Map failure (fault injection)"));
        }
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr) || mapped.pData == nullptr)
    {
        return Result<None>::Failure(MakeHResultError(
            FAILED(hr) ? hr : E_FAIL, stageField, "D3D11 constant buffer Map failed"));
    }
    std::memcpy(mapped.pData, data, byteCount);
    context->Unmap(buffer, 0);
    return Result<None>::Success();
}

Result<None> ValidateFloatSetting(float value, const char* field)
{
    if (!std::isfinite(value))
    {
        return MakeInvalidSettingsResult(field, "Value must be finite.");
    }
    const SettingDescriptor* descriptor = FindSettingDescriptor(field);
    if (descriptor == nullptr)
    {
        return MakeInvalidSettingsResult(field, "Setting descriptor is missing.");
    }
    if (value < static_cast<float>(descriptor->Minimum) || value > static_cast<float>(descriptor->Maximum))
    {
        return MakeInvalidSettingsResult(field, "Value is outside canonical bounds.");
    }
    return Result<None>::Success();
}

Result<None> ValidateEnumSetting(std::int64_t value, const char* field)
{
    const SettingDescriptor* descriptor = FindSettingDescriptor(field);
    if (descriptor == nullptr)
    {
        return MakeInvalidSettingsResult(field, "Setting descriptor is missing.");
    }
    const std::size_t count = descriptor->EnumValueCount < descriptor->EnumValues.size()
        ? descriptor->EnumValueCount
        : descriptor->EnumValues.size();
    for (std::size_t i = 0; i < count; ++i)
    {
        if (descriptor->EnumValues[i] == value)
        {
            return Result<None>::Success();
        }
    }
    return MakeInvalidSettingsResult(field, "Enumeration value is not supported.");
}

Result<None> ValidateCameraForRender(const Camera& camera)
{
    if (!camera.Right.IsFinite()) return MakeInvalidSettingsResult("camera.right", "Vector must be finite.");
    if (!camera.Up.IsFinite()) return MakeInvalidSettingsResult("camera.up", "Vector must be finite.");
    if (!camera.Forward.IsFinite()) return MakeInvalidSettingsResult("camera.forward", "Vector must be finite.");
    if (!std::isfinite(camera.VerticalFovRadians))
    {
        return MakeInvalidSettingsResult("camera.verticalFovRadians", "Value must be finite.");
    }
    const double fov = static_cast<double>(camera.VerticalFovRadians);
    if (!(fov > 0.0 && fov < std::numbers::pi_v<double>))
    {
        return MakeInvalidSettingsResult("camera.verticalFovRadians", "Vertical FOV must be in the open interval (0, pi).");
    }
    if (!camera.IsOrthonormal(1e-4F))
    {
        return MakeInvalidSettingsResult("camera.basis", "Camera basis must be orthonormal.");
    }
    return Result<None>::Success();
}

Result<None> ValidateSettingsForRender(const RenderSettings& settings)
{
    auto r = ValidateFloatSetting(settings.Exposure, "render.exposure");
    if (r.HasError()) return r;
    r = ValidateEnumSetting(static_cast<std::int64_t>(settings.SizeMode), "render.starSizeMode");
    if (r.HasError()) return r;
    r = ValidateFloatSetting(settings.AngularSigma, "render.angularSigma");
    if (r.HasError()) return r;
    r = ValidateFloatSetting(settings.LegacyPixelSigma, "render.legacyPixelSigma");
    if (r.HasError()) return r;
    r = ValidateFloatSetting(settings.BloomThreshold, "render.bloomThreshold");
    if (r.HasError()) return r;
    r = ValidateFloatSetting(settings.BloomIntensity, "render.bloomIntensity");
    if (r.HasError()) return r;
    r = ValidateEnumSetting(static_cast<std::int64_t>(settings.Bloom), "render.bloomMode");
    if (r.HasError()) return r;
    r = ValidateEnumSetting(static_cast<std::int64_t>(settings.Tonemapping), "render.toneMapping");
    if (r.HasError()) return r;
    r = ValidateEnumSetting(static_cast<std::int64_t>(settings.Output), "render.outputTransform");
    if (r.HasError()) return r;
    r = ValidateFloatSetting(settings.ExtinctionPreview, "render.extinctionPreview");
    if (r.HasError()) return r;
    return ValidateFloatSetting(settings.DimmingPreview, "render.dimmingPreview");
}

constexpr std::array<std::uint32_t, 5> kCubemapFaceSizes = {256U, 512U, 1024U, 2048U, 4096U};

struct CubemapFaceBasis
{
    Vector3 Right;
    Vector3 Up;
    Vector3 Forward;
};

constexpr std::array<CubemapFaceBasis, 6> kCubemapBases = {{
    {Vector3{0.0F, 0.0F, -1.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{1.0F, 0.0F, 0.0F}},
    {Vector3{0.0F, 0.0F, 1.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{-1.0F, 0.0F, 0.0F}},
    {Vector3{-1.0F, 0.0F, 0.0F}, Vector3{0.0F, 0.0F, 1.0F}, Vector3{0.0F, 1.0F, 0.0F}},
    {Vector3{1.0F, 0.0F, 0.0F}, Vector3{0.0F, 0.0F, 1.0F}, Vector3{0.0F, -1.0F, 0.0F}},
    {Vector3{1.0F, 0.0F, 0.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{0.0F, 0.0F, 1.0F}},
    {Vector3{-1.0F, 0.0F, 0.0F}, Vector3{0.0F, 1.0F, 0.0F}, Vector3{0.0F, 0.0F, -1.0F}}
}};

bool IsRemovalHResult(HRESULT hr) noexcept
{
    return hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET
        || hr == DXGI_ERROR_DEVICE_HUNG;
}

template <typename RestoreFn>
class ScopeExitGuard
{
public:
    explicit ScopeExitGuard(RestoreFn fn) noexcept : Fn_(std::move(fn)) {}
    ~ScopeExitGuard() noexcept { Fn_(); }

    ScopeExitGuard(const ScopeExitGuard&) = delete;
    ScopeExitGuard& operator=(const ScopeExitGuard&) = delete;

private:
    RestoreFn Fn_;
};
}

namespace TheStars
{
struct D3D11Renderer::Impl
{
    ID3D11Device* Device = nullptr;
    ID3D11DeviceContext* Context = nullptr;
    ComPtr<ID3D11SamplerState> LinearSampler;
    ComPtr<ID3D11SamplerState> PointSampler;
    ComPtr<ID3D11BlendState> AdditiveBlend;
    ComPtr<ID3D11RasterizerState> Rasterizer;
    ComPtr<ID3D11DepthStencilState> DepthStencil;
    ComPtr<ID3D11Buffer> StarSplatCB;
    ComPtr<ID3D11VertexShader> StarSplatVS;
    ComPtr<ID3D11PixelShader> StarSplatPS;
    ComPtr<ID3D11ComputeShader> StarVisibilityCS;
    ComPtr<ID3D11ComputeShader> StarBlockScanCS;
    ComPtr<ID3D11ComputeShader> StarScatterCS;
    ComPtr<ID3D11BlendState> CompositeBlend;
    ComPtr<ID3D11Buffer> CompositeCB;
    ComPtr<ID3D11VertexShader> FullscreenVS;
    ComPtr<ID3D11PixelShader> ClassicCompositePS;
    RenderTargetTextureResources HdrTarget;
    RenderTargetTextureResources SoftTempTarget;
    RenderTargetTextureResources SoftBlurTarget;
    ComPtr<ID3D11Buffer> SoftPrefilterCB;
    ComPtr<ID3D11Buffer> SoftBlurCB;
    ComPtr<ID3D11PixelShader> SoftPrefilterPS;
    ComPtr<ID3D11PixelShader> SoftBlurXPS;
    ComPtr<ID3D11PixelShader> SoftBlurYPS;
    ComPtr<ID3D11PixelShader> SoftCompositePS;
    std::uint32_t AllocatedHdrWidth = 0;
    std::uint32_t AllocatedHdrHeight = 0;
    ComPtr<ID3D11Buffer> CatalogBuffer;
    ComPtr<ID3D11ShaderResourceView> CatalogSrv;
    OrderedCompactionResources Compaction;
    Catalog StoredCatalog;
    EulerDegrees CatalogRotation{};
    std::uint32_t CatalogCount = 0;
    std::uint32_t TargetWidth = 0;
    std::uint32_t TargetHeight = 0;
    bool HasTargetGeometry = false;
    RenderStatistics Statistics{};
    D3D11GpuTimer GpuTimer;
    bool SuppressTiming = false;

    bool VisibleCountDirty = true;
    std::uint64_t CachedVisibleCount = 0;
    Camera LastCountCamera{};
    RenderSettings LastCountSettings{};
    std::uint32_t LastCountWidth = 0;
    std::uint32_t LastCountHeight = 0;
    double VisibleCountMinIntervalMs = 0.0;
    std::chrono::steady_clock::time_point LastVisibleCountRefresh{};
    bool HasVisibleCountRefresh = false;
    bool SuppressVisibleCount = false;

    long SimulatedRenderFailureHr = 0;
    D3D11FaultContext* FaultContext = nullptr;
    bool DeviceLost = false;
    long DeviceLostPlatformCode = 0;
};

D3D11Renderer::D3D11Renderer(std::unique_ptr<Impl> impl) noexcept : Impl_(std::move(impl))
{
}

D3D11Renderer::~D3D11Renderer() = default;

namespace Testing
{
void SetSimulatedRenderFailureForTesting(D3D11Renderer* renderer, long failureHresult)
{
    if (renderer != nullptr && renderer->Impl_ != nullptr)
    {
        renderer->Impl_->SimulatedRenderFailureHr = failureHresult;
    }
}

Result<std::unique_ptr<D3D11Renderer>> CreateWithGpuTimerBackendForTesting(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext,
    IGpuTimerQueryBackend* timerBackend)
{
    return D3D11Renderer::CreateInternal(device, immediateContext, timerBackend);
}

Result<std::unique_ptr<D3D11Renderer>> CreateWithFaultContextForTesting(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext,
    D3D11FaultContext* faultContext,
    IGpuTimerQueryBackend* timerBackend)
{
    return D3D11Renderer::CreateInternal(device, immediateContext, timerBackend, faultContext);
}

void SetResourceFaultContextForTesting(D3D11Renderer* renderer, D3D11FaultContext* faultContext)
{
    if (renderer != nullptr && renderer->Impl_ != nullptr)
    {
        renderer->Impl_->FaultContext = faultContext;
    }
}
}

Result<std::unique_ptr<D3D11Renderer>> D3D11Renderer::Create(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext)
{
    return CreateInternal(device, immediateContext, nullptr, nullptr);
}

Result<std::unique_ptr<D3D11Renderer>> D3D11Renderer::CreateInternal(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext,
    IGpuTimerQueryBackend* timerBackend,
    D3D11FaultContext* faultContext)
{
    if (device == nullptr)
    {
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(
            MakeInvalidInputError("device", "D3D11Renderer::Create requires a non-null device"));
    }
    if (immediateContext == nullptr)
    {
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(MakeInvalidInputError(
            "immediateContext", "D3D11Renderer::Create requires a non-null immediate context"));
    }
    if (immediateContext->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE)
    {
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(MakeInvalidInputError(
            "immediateContext", "D3D11Renderer::Create requires an immediate context; deferred contexts are unsupported"));
    }

    ComPtr<ID3D11Device> contextDevice;
    immediateContext->GetDevice(contextDevice.GetAddressOf());
    if (contextDevice.Get() != device)
    {
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(MakeInvalidInputError(
            "immediateContext", "D3D11Renderer::Create context belongs to a different device"));
    }

    try
    {
        auto impl = std::make_unique<Impl>();
        impl->Device = device;
        impl->Context = immediateContext;
        impl->FaultContext = faultContext;

        auto timerInit = impl->GpuTimer.Initialize(device, immediateContext, timerBackend);
        if (timerInit.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(timerInit.Error());
        }

        D3D11_SAMPLER_DESC linearSampler{};
        linearSampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        linearSampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        linearSampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        linearSampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        linearSampler.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        linearSampler.MaxLOD = D3D11_FLOAT32_MAX;
        auto linearSamplerResult = D3D11ResourceFactory::CreateSamplerState(
            device, linearSampler, "renderer.linearSampler", faultContext);
        if (linearSamplerResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(linearSamplerResult.Error());
        }
        impl->LinearSampler = std::move(linearSamplerResult).Value();

        D3D11_SAMPLER_DESC pointSampler = linearSampler;
        pointSampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        auto pointSamplerResult = D3D11ResourceFactory::CreateSamplerState(
            device, pointSampler, "renderer.pointSampler", faultContext);
        if (pointSamplerResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(pointSamplerResult.Error());
        }
        impl->PointSampler = std::move(pointSamplerResult).Value();

        D3D11_BLEND_DESC blend{};
        blend.AlphaToCoverageEnable = FALSE;
        blend.IndependentBlendEnable = FALSE;
        blend.RenderTarget[0].BlendEnable = TRUE;
        blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        blend.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
        blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        auto blendResult = D3D11ResourceFactory::CreateBlendState(
            device, blend, "renderer.additiveBlend", faultContext);
        if (blendResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(blendResult.Error());
        }
        impl->AdditiveBlend = std::move(blendResult).Value();

        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;
        auto rasterResult = D3D11ResourceFactory::CreateRasterizerState(
            device, raster, "renderer.rasterizerState", faultContext);
        if (rasterResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(rasterResult.Error());
        }
        impl->Rasterizer = std::move(rasterResult).Value();

        D3D11_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable = FALSE;
        depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
        depth.StencilEnable = FALSE;
        depth.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
        depth.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
        depth.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        depth.BackFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
        depth.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
        depth.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
        depth.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        auto depthResult = D3D11ResourceFactory::CreateDepthStencilState(
            device, depth, "renderer.depthStencilState", faultContext);
        if (depthResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(depthResult.Error());
        }
        impl->DepthStencil = std::move(depthResult).Value();

        D3D11_BUFFER_DESC cbDesc{};
        cbDesc.ByteWidth = sizeof(StarSplatConstantsData);
        cbDesc.Usage = D3D11_USAGE_DYNAMIC;
        cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        auto cbResult = D3D11ResourceFactory::CreateBuffer(
            device, cbDesc, nullptr, "renderer.starSplatCB", faultContext);
        if (cbResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(cbResult.Error());
        }
        impl->StarSplatCB = std::move(cbResult).Value();

        auto vsResult = D3D11ResourceFactory::CreateVertexShader(
            device, kStarSplatVertexShader, kStarSplatVertexShaderSize, "renderer.starSplatVS", faultContext);
        if (vsResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(vsResult.Error());
        }
        impl->StarSplatVS = std::move(vsResult).Value();

        auto psResult = D3D11ResourceFactory::CreatePixelShader(
            device, kStarSplatPixelShader, kStarSplatPixelShaderSize, "renderer.starSplatPS", faultContext);
        if (psResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(psResult.Error());
        }
        impl->StarSplatPS = std::move(psResult).Value();

        const unsigned char* computeArrays[3] = {
            kStarSplatVisibilityShader, kStarSplatScanBlocksShader, kStarSplatScatterShader};
        const std::size_t computeSizes[3] = {
            kStarSplatVisibilityShaderSize, kStarSplatScanBlocksShaderSize, kStarSplatScatterShaderSize};
        const char* computeStages[3] = {
            "renderer.starVisibilityCS", "renderer.starBlockScanCS", "renderer.starScatterCS"};
        ComPtr<ID3D11ComputeShader>* computeTargets[3] = {
            &impl->StarVisibilityCS, &impl->StarBlockScanCS, &impl->StarScatterCS};
        for (int i = 0; i < 3; ++i)
        {
            auto computeResult = D3D11ResourceFactory::CreateComputeShader(
                device, computeArrays[i], computeSizes[i], computeStages[i], faultContext);
            if (computeResult.HasError())
            {
                return Result<std::unique_ptr<D3D11Renderer>>::Failure(computeResult.Error());
            }
            *computeTargets[i] = std::move(computeResult).Value();
        }

        D3D11_BLEND_DESC compositeBlendDesc{};
        compositeBlendDesc.AlphaToCoverageEnable = FALSE;
        compositeBlendDesc.IndependentBlendEnable = FALSE;
        compositeBlendDesc.RenderTarget[0].BlendEnable = TRUE;
        compositeBlendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        compositeBlendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
        compositeBlendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        compositeBlendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
        compositeBlendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        compositeBlendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        compositeBlendDesc.RenderTarget[0].RenderTargetWriteMask =
            D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
        auto compositeBlendResult = D3D11ResourceFactory::CreateBlendState(
            device, compositeBlendDesc, "renderer.compositeBlend", faultContext);
        if (compositeBlendResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(compositeBlendResult.Error());
        }
        impl->CompositeBlend = std::move(compositeBlendResult).Value();

        D3D11_BUFFER_DESC compositeCbDesc{};
        compositeCbDesc.ByteWidth = sizeof(ClassicCompositeConstantsData);
        compositeCbDesc.Usage = D3D11_USAGE_DYNAMIC;
        compositeCbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        compositeCbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        auto compositeCbResult = D3D11ResourceFactory::CreateBuffer(
            device, compositeCbDesc, nullptr, "renderer.classicCompositeCB", faultContext);
        if (compositeCbResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(compositeCbResult.Error());
        }
        impl->CompositeCB = std::move(compositeCbResult).Value();

        auto fsVsResult = D3D11ResourceFactory::CreateVertexShader(
            device, kFullscreenVertexShader, kFullscreenVertexShaderSize, "renderer.fullscreenVS", faultContext);
        if (fsVsResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(fsVsResult.Error());
        }
        impl->FullscreenVS = std::move(fsVsResult).Value();

        auto ccPsResult = D3D11ResourceFactory::CreatePixelShader(
            device, kClassicCompositePixelShader, kClassicCompositePixelShaderSize, "renderer.classicCompositePS", faultContext);
        if (ccPsResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(ccPsResult.Error());
        }
        impl->ClassicCompositePS = std::move(ccPsResult).Value();

        D3D11_BUFFER_DESC softPrefCbDesc{};
        softPrefCbDesc.ByteWidth = sizeof(SoftPrefilterConstantsData);
        softPrefCbDesc.Usage = D3D11_USAGE_DYNAMIC;
        softPrefCbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        softPrefCbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        auto softPrefCbResult = D3D11ResourceFactory::CreateBuffer(
            device, softPrefCbDesc, nullptr, "renderer.softPrefilterCB", faultContext);
        if (softPrefCbResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(softPrefCbResult.Error());
        }
        impl->SoftPrefilterCB = std::move(softPrefCbResult).Value();

        D3D11_BUFFER_DESC softBlurCbDesc = softPrefCbDesc;
        softBlurCbDesc.ByteWidth = sizeof(SoftBlurConstantsData);
        auto softBlurCbResult = D3D11ResourceFactory::CreateBuffer(
            device, softBlurCbDesc, nullptr, "renderer.softBlurCB", faultContext);
        if (softBlurCbResult.HasError())
        {
            return Result<std::unique_ptr<D3D11Renderer>>::Failure(softBlurCbResult.Error());
        }
        impl->SoftBlurCB = std::move(softBlurCbResult).Value();

        const unsigned char* softPsArrays[4] = {
            kSoftPrefilterPixelShader, kBlurXPixelShader, kBlurYPixelShader,
            kSoftCompositePixelShader};
        const std::size_t softPsSizes[4] = {
            kSoftPrefilterPixelShaderSize, kBlurXPixelShaderSize, kBlurYPixelShaderSize,
            kSoftCompositePixelShaderSize};
        const char* softPsStages[4] = {
            "renderer.softPrefilterPS", "renderer.softBlurXPS", "renderer.softBlurYPS",
            "renderer.softCompositePS"};
        ComPtr<ID3D11PixelShader>* softPsTargets[4] = {
            &impl->SoftPrefilterPS, &impl->SoftBlurXPS, &impl->SoftBlurYPS,
            &impl->SoftCompositePS};
        for (int i = 0; i < 4; ++i)
        {
            auto softPsResult = D3D11ResourceFactory::CreatePixelShader(
                device, softPsArrays[i], softPsSizes[i], softPsStages[i], faultContext);
            if (softPsResult.HasError())
            {
                return Result<std::unique_ptr<D3D11Renderer>>::Failure(softPsResult.Error());
            }
            *softPsTargets[i] = std::move(softPsResult).Value();
        }

        return Result<std::unique_ptr<D3D11Renderer>>::Success(
            std::unique_ptr<D3D11Renderer>(new D3D11Renderer(std::move(impl))));
    }
    catch (const std::bad_alloc&)
    {
        Error error(ErrorCode::RenderInitializationFailed, "D3D11Renderer::Create failed to allocate renderer state");
        error.Field = "renderer";
        return Result<std::unique_ptr<D3D11Renderer>>::Failure(error);
    }
}

Result<None> D3D11Renderer::SetCatalog(const Catalog& catalog)
{
    try
    {
        if (Impl_->DeviceLost)
        {
            return Result<None>::Failure(MakeDeviceLostLatchedError(Impl_->DeviceLostPlatformCode));
        }
        auto trackResult = [this](Result<None> r) -> Result<None>
        {
            if (r.HasError() && r.Error().Code == ErrorCode::DeviceRemoved)
            {
                Impl_->DeviceLost = true;
                if (r.Error().PlatformCode.has_value())
                {
                    Impl_->DeviceLostPlatformCode = static_cast<long>(*r.Error().PlatformCode);
                }
            }
            return r;
        };
        const auto report = CatalogValidator::Validate(catalog);
        if (report.HasErrors())
        {
            return Result<None>::Failure(report.Errors.front());
        }
        if (catalog.Size() > static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()))
        {
            return Result<None>::Failure(
                MakeInvalidInputError("catalog", "Catalog star count exceeds uint32 upload limit"));
        }

        Catalog candidateCatalog = catalog;
        const EulerDegrees candidateRotation = catalog.Metadata().Rotation;
        const std::size_t count = candidateCatalog.Size();

        ComPtr<ID3D11Buffer> newBuffer;
        ComPtr<ID3D11ShaderResourceView> newSrv;
        OrderedCompactionResources newCompaction;
        if (count > 0)
        {
            std::vector<GpuStarData> gpuStars(count);
            const auto& stars = candidateCatalog.Stars();
            for (std::size_t i = 0; i < count; ++i)
            {
                const StarRecord& star = stars[i];
                GpuStarData& dst = gpuStars[i];
                dst.SourceId = static_cast<std::uint32_t>(star.Id.Value & 0xFFFFFFFFull);
                dst.DistancePc = star.DistancePc.value_or(0.0F);
                dst.SpectralType = static_cast<std::uint32_t>(star.SpectralType);
                dst.Flags = static_cast<std::uint32_t>(star.Flags);
                dst.Direction[0] = star.Direction.X;
                dst.Direction[1] = star.Direction.Y;
                dst.Direction[2] = star.Direction.Z;
                dst.ApparentMagnitude = star.ApparentMagnitude;
                dst.Color[0] = star.Color.R;
                dst.Color[1] = star.Color.G;
                dst.Color[2] = star.Color.B;
                dst.TemperatureK = star.TemperatureK;
            }

            auto bufferResult = D3D11ResourceFactory::CreateStructuredBuffer(
                Impl_->Device,
                static_cast<std::uint32_t>(sizeof(GpuStarData)),
                static_cast<std::uint32_t>(count),
                false,
                gpuStars.data(),
                "catalog.buffer", Impl_->FaultContext);
            if (bufferResult.HasError())
            {
                return trackResult(Result<None>::Failure(bufferResult.Error()));
            }
            newBuffer = std::move(bufferResult).Value();

            auto srvResult = D3D11ResourceFactory::CreateShaderResourceView(
                Impl_->Device, newBuffer.Get(), nullptr, "catalog.srv", Impl_->FaultContext);
            if (srvResult.HasError())
            {
                return trackResult(Result<None>::Failure(srvResult.Error()));
            }
            newSrv = std::move(srvResult).Value();

            auto compactionResult = CreateOrderedCompactionResources(
                Impl_->Device, static_cast<std::uint32_t>(count), Impl_->FaultContext);
            if (compactionResult.HasError())
            {
                return trackResult(Result<None>::Failure(compactionResult.Error()));
            }
            newCompaction = std::move(compactionResult).Value();
        }

        Impl_->CatalogBuffer = std::move(newBuffer);
        Impl_->CatalogSrv = std::move(newSrv);
        Impl_->Compaction = std::move(newCompaction);
        Impl_->StoredCatalog = std::move(candidateCatalog);
        Impl_->CatalogRotation = candidateRotation;
        Impl_->CatalogCount = static_cast<std::uint32_t>(count);
        Impl_->Statistics.CatalogStarCount = static_cast<std::uint64_t>(count);
        Impl_->VisibleCountDirty = true;
        Impl_->Statistics.VisibleCountValid = false;
        return Result<None>::Success();
    }
    catch (const std::bad_alloc&)
    {
        Error error(ErrorCode::RenderInitializationFailed, "SetCatalog failed to allocate catalog upload storage");
        error.Field = "catalogUpload";
        return Result<None>::Failure(error);
    }
}

Result<None> D3D11Renderer::ResizeTarget(std::uint32_t width, std::uint32_t height)
{
    try
    {
        if (Impl_->DeviceLost)
        {
            return Result<None>::Failure(MakeDeviceLostLatchedError(Impl_->DeviceLostPlatformCode));
        }
        auto trackResult = [this](Result<None> r) -> Result<None>
        {
            if (r.HasError() && r.Error().Code == ErrorCode::DeviceRemoved)
            {
                Impl_->DeviceLost = true;
                if (r.Error().PlatformCode.has_value())
                {
                    Impl_->DeviceLostPlatformCode = static_cast<long>(*r.Error().PlatformCode);
                }
            }
            return r;
        };
        if (width == 0)
        {
            return Result<None>::Failure(MakeInvalidInputError("width", "ResizeTarget width must be nonzero"));
        }
        if (height == 0)
        {
            return Result<None>::Failure(MakeInvalidInputError("height", "ResizeTarget height must be nonzero"));
        }
        if (Impl_->HdrTarget.Texture != nullptr
            && Impl_->SoftTempTarget.Texture != nullptr
            && Impl_->SoftBlurTarget.Texture != nullptr
            && Impl_->AllocatedHdrWidth == width && Impl_->AllocatedHdrHeight == height)
        {
            Impl_->TargetWidth = width;
            Impl_->TargetHeight = height;
            Impl_->HasTargetGeometry = true;
            Impl_->VisibleCountDirty = true;
            Impl_->Statistics.VisibleCountValid = false;
            return Result<None>::Success();
        }

        const std::uint32_t halfW = (width / 2U == 0U) ? 1U : (width / 2U);
        const std::uint32_t halfH = (height / 2U == 0U) ? 1U : (height / 2U);

        auto hdrResult = D3D11ResourceFactory::CreateRenderTargetTexture(
            Impl_->Device, width, height, DXGI_FORMAT_R11G11B10_FLOAT, 0U, "renderer.hdrTarget", Impl_->FaultContext);
        if (hdrResult.HasError())
        {
            return trackResult(Result<None>::Failure(hdrResult.Error()));
        }
        auto tempResult = D3D11ResourceFactory::CreateRenderTargetTexture(
            Impl_->Device, halfW, halfH, DXGI_FORMAT_R11G11B10_FLOAT, 0U, "renderer.softTempTarget", Impl_->FaultContext);
        if (tempResult.HasError())
        {
            return trackResult(Result<None>::Failure(tempResult.Error()));
        }
        auto blurResult = D3D11ResourceFactory::CreateRenderTargetTexture(
            Impl_->Device, halfW, halfH, DXGI_FORMAT_R11G11B10_FLOAT, 0U, "renderer.softBlurTarget", Impl_->FaultContext);
        if (blurResult.HasError())
        {
            return trackResult(Result<None>::Failure(blurResult.Error()));
        }

        RenderTargetTextureResources newHdr = std::move(hdrResult).Value();
        RenderTargetTextureResources newTemp = std::move(tempResult).Value();
        RenderTargetTextureResources newBlur = std::move(blurResult).Value();

        Impl_->HdrTarget = std::move(newHdr);
        Impl_->SoftTempTarget = std::move(newTemp);
        Impl_->SoftBlurTarget = std::move(newBlur);
        Impl_->AllocatedHdrWidth = width;
        Impl_->AllocatedHdrHeight = height;
        Impl_->TargetWidth = width;
        Impl_->TargetHeight = height;
        Impl_->HasTargetGeometry = true;
        Impl_->VisibleCountDirty = true;
        Impl_->Statistics.VisibleCountValid = false;
        return Result<None>::Success();
    }
    catch (const std::bad_alloc&)
    {
        Error error(ErrorCode::RenderInitializationFailed, "ResizeTarget failed to allocate render target storage");
        error.Field = "resizeTarget";
        return Result<None>::Failure(std::move(error));
    }
}

Result<None> D3D11Renderer::Render(
    const Camera& camera,
    const RenderSettings& settings,
    const RenderTarget& target)
{
    D3D11RenderStateScope stateScope(Impl_->Context);
    auto trackResult = [this](Result<None> r) -> Result<None>
    {
        if (r.HasError() && r.Error().Code == ErrorCode::DeviceRemoved)
        {
            Impl_->DeviceLost = true;
            if (r.Error().PlatformCode.has_value())
            {
                Impl_->DeviceLostPlatformCode = static_cast<long>(*r.Error().PlatformCode);
            }
        }
        return r;
    };

    if (Impl_->DeviceLost)
    {
        return Result<None>::Failure(MakeDeviceLostLatchedError(Impl_->DeviceLostPlatformCode));
    }
    if (target.Rtv == nullptr)
    {
        return Result<None>::Failure(
            MakeInvalidInputError("target.Rtv", "Render target RTV must be non-null"));
    }
    if (!target.IsValid() || !Impl_->HasTargetGeometry || Impl_->HdrTarget.Rtv == nullptr
        || Impl_->HdrTarget.Srv == nullptr || Impl_->SoftTempTarget.Rtv == nullptr
        || Impl_->SoftTempTarget.Srv == nullptr || Impl_->SoftBlurTarget.Rtv == nullptr
        || target.Width != Impl_->TargetWidth || target.Height != Impl_->TargetHeight)
    {
        return Result<None>::Failure(
            MakeInvalidInputError("target", "Render target dimensions must match prior ResizeTarget dimensions"));
    }

    ComPtr<ID3D11Device> rtvDevice;
    target.Rtv->GetDevice(rtvDevice.GetAddressOf());
    if (rtvDevice.Get() != Impl_->Device)
    {
        return Result<None>::Failure(
            MakeInvalidInputError("target.Rtv", "Render target RTV belongs to a different D3D11 device"));
    }
    rtvDevice.Reset();

    const auto cameraValidation = ValidateCameraForRender(camera);
    if (cameraValidation.HasError())
    {
        return Result<None>::Failure(cameraValidation.Error());
    }
    const auto settingsValidation = ValidateSettingsForRender(settings);
    if (settingsValidation.HasError())
    {
        return Result<None>::Failure(settingsValidation.Error());
    }

    const HRESULT simHr = static_cast<HRESULT>(Impl_->SimulatedRenderFailureHr);
    if (Impl_->SimulatedRenderFailureHr != 0 && FAILED(simHr))
    {
        return trackResult(Result<None>::Failure(MakeHResultError(
            simHr, "simulatedRenderFailure", "Simulated render failure from internal test seam")));
    }

    StarSplatConstantsData constants{};
    constants.CameraRight[0] = camera.Right.X;
    constants.CameraRight[1] = camera.Right.Y;
    constants.CameraRight[2] = camera.Right.Z;
    constants.CameraUp[0] = camera.Up.X;
    constants.CameraUp[1] = camera.Up.Y;
    constants.CameraUp[2] = camera.Up.Z;
    constants.CameraForward[0] = camera.Forward.X;
    constants.CameraForward[1] = camera.Forward.Y;
    constants.CameraForward[2] = camera.Forward.Z;
    constants.VerticalFovRadians = camera.VerticalFovRadians;
    constants.AspectRatio = static_cast<float>(target.Width) / static_cast<float>(target.Height);
    constants.TargetSize[0] = static_cast<float>(target.Width);
    constants.TargetSize[1] = static_cast<float>(target.Height);
    constants.Exposure = settings.Exposure;
    constants.StarSizeMode = static_cast<std::int32_t>(settings.SizeMode);
    constants.AngularSigmaArcmin = settings.AngularSigma;
    constants.LegacyPixelSigma = settings.LegacyPixelSigma;
    constants.RotationX = Impl_->CatalogRotation.X;
    constants.RotationY = Impl_->CatalogRotation.Y;
    constants.RotationZ = Impl_->CatalogRotation.Z;
    constants.CatalogCount = Impl_->CatalogCount;

    ClassicCompositeConstantsData compConstants{};
    const float targetW = static_cast<float>(target.Width);
    const float targetH = static_cast<float>(target.Height);
    compConstants.ScreenSize[0] = targetW;
    compConstants.ScreenSize[1] = targetH;
    compConstants.InvScreenSize[0] = 1.0F / targetW;
    compConstants.InvScreenSize[1] = 1.0F / targetH;
    compConstants.BloomThreshold = settings.BloomThreshold;
    compConstants.BloomIntensity = settings.BloomIntensity;
    compConstants.ExtinctionPreview = settings.ExtinctionPreview;
    compConstants.DimmingPreview = settings.DimmingPreview;
    compConstants.EnableTonemapping = static_cast<std::int32_t>(settings.Tonemapping);
    compConstants.OutputSrgb = static_cast<std::int32_t>(settings.Output);

    auto starCbMap = UploadConstantBuffer(
        Impl_->Context, Impl_->StarSplatCB.Get(), &constants, sizeof(constants), "starSplatCB", Impl_->FaultContext);
    if (starCbMap.HasError())
    {
        return trackResult(starCbMap);
    }
    auto compCbMap = UploadConstantBuffer(
        Impl_->Context, Impl_->CompositeCB.Get(), &compConstants, sizeof(compConstants), "compositeCB", Impl_->FaultContext);
    if (compCbMap.HasError())
    {
        return trackResult(compCbMap);
    }

    const bool softZeroBloom = (settings.Bloom == BloomMode::SoftHdr && settings.BloomIntensity == 0.0F);
    if (!Impl_->SuppressTiming)
    {
        Impl_->GpuTimer.BeginFrame(settings.Bloom, Impl_->Statistics.FrameSequence + 1, softZeroBloom);
    }
    ScopeExitGuard timingAbortGuard([&]()
    {
        if (!Impl_->SuppressTiming)
        {
            Impl_->GpuTimer.AbortFrameIfActive();
        }
    });
    if (!Impl_->SuppressTiming && Impl_->GpuTimer.HasDeviceRemovedError())
    {
        const HRESULT removedHr = static_cast<HRESULT>(Impl_->GpuTimer.DeviceRemovedPlatformCode());
        return trackResult(Result<None>::Failure(MakeHResultError(
            removedHr, "gpuTimer", "D3D11 device removed during GPU timing query readback", true)));
    }

    const D3D11_VIEWPORT viewport{0.0F, 0.0F, targetW, targetH, 0.0F, 1.0F};
    const float blendFactor[4] = {1.0F, 1.0F, 1.0F, 1.0F};
    const float hdrClearColor[4] = {0.0F, 0.0F, 0.0F, 0.0F};

    if (!Impl_->SuppressTiming)
    {
        Impl_->GpuTimer.BeginPass(RenderPass::StarSplat);
    }
    // Pass 1: clear internal linear HDR target (never caller RTV) and splat stars additively.
    Impl_->Context->ClearRenderTargetView(Impl_->HdrTarget.Rtv.Get(), hdrClearColor);
    Impl_->Context->RSSetViewports(1, &viewport);
    ID3D11RenderTargetView* hdrRtv = Impl_->HdrTarget.Rtv.Get();
    Impl_->Context->OMSetRenderTargets(1, &hdrRtv, nullptr);
    Impl_->Context->OMSetBlendState(Impl_->AdditiveBlend.Get(), blendFactor, 0xFFFFFFFFU);
    Impl_->Context->OMSetDepthStencilState(Impl_->DepthStencil.Get(), 0);
    Impl_->Context->RSSetState(Impl_->Rasterizer.Get());
    Impl_->Context->IASetInputLayout(nullptr);
    Impl_->Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    Impl_->Context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);
    Impl_->Context->VSSetShader(Impl_->StarSplatVS.Get(), nullptr, 0);
    Impl_->Context->PSSetShader(Impl_->StarSplatPS.Get(), nullptr, 0);
    ID3D11Buffer* starCb = Impl_->StarSplatCB.Get();
    ID3D11ShaderResourceView* catalogSrv = Impl_->CatalogSrv.Get();
    if (Impl_->CatalogCount > 0)
    {
        Impl_->Context->CSSetConstantBuffers(0, 1, &starCb);
        Impl_->Context->CSSetShaderResources(0, 1, &catalogSrv);
        ID3D11UnorderedAccessView* compactionUavs[5] = {
            Impl_->Compaction.Visibility.Uav.Get(),
            Impl_->Compaction.LocalPrefixes.Uav.Get(),
            Impl_->Compaction.BlockTotals.Uav.Get(),
            Impl_->Compaction.VisibleIndices.Uav.Get(),
            Impl_->Compaction.IndirectArgs.Uav.Get()};
        Impl_->Context->CSSetUnorderedAccessViews(0, 5, compactionUavs, nullptr);

        const std::uint32_t blockCount = Impl_->CatalogCount / 256U + (Impl_->CatalogCount % 256U != 0U ? 1U : 0U);
        Impl_->Context->CSSetShader(Impl_->StarVisibilityCS.Get(), nullptr, 0);
        Impl_->Context->Dispatch(blockCount, 1, 1);
        Impl_->Context->CSSetShader(Impl_->StarBlockScanCS.Get(), nullptr, 0);
        Impl_->Context->Dispatch(1, 1, 1);
        Impl_->Context->CSSetShader(Impl_->StarScatterCS.Get(), nullptr, 0);
        Impl_->Context->Dispatch(blockCount, 1, 1);

        ID3D11UnorderedAccessView* nullCompactionUavs[5] = {};
        Impl_->Context->CSSetUnorderedAccessViews(0, 5, nullCompactionUavs, nullptr);
    }

    Impl_->Context->VSSetConstantBuffers(0, 1, &starCb);
    ID3D11ShaderResourceView* starSrvs[2] = {catalogSrv, Impl_->Compaction.VisibleIndicesSrv.Get()};
    Impl_->Context->VSSetShaderResources(0, 2, starSrvs);
    if (Impl_->CatalogCount > 0)
    {
        Impl_->Context->DrawInstancedIndirect(Impl_->Compaction.IndirectArgs.Buffer.Get(), 0);
    }
    if (!Impl_->SuppressTiming)
    {
        Impl_->GpuTimer.EndPass(RenderPass::StarSplat);
    }

    ID3D11RenderTargetView* callerRtv = target.Rtv;
    ID3D11ShaderResourceView* hdrSrv = Impl_->HdrTarget.Srv.Get();
    ID3D11Buffer* compCb = Impl_->CompositeCB.Get();
    ID3D11SamplerState* linearSampler = Impl_->LinearSampler.Get();
    ID3D11Buffer* nullVsCb = nullptr;

    if (settings.Bloom == BloomMode::Classic)
    {
        // Classic composite from HDR SRV onto caller RTV with additive RGB and alpha write off.
        Impl_->Context->OMSetRenderTargets(1, &callerRtv, nullptr);
        Impl_->Context->PSSetShaderResources(0, 1, &hdrSrv);
        Impl_->Context->PSSetConstantBuffers(0, 1, &compCb);
        Impl_->Context->PSSetSamplers(0, 1, &linearSampler);
        Impl_->Context->OMSetBlendState(Impl_->CompositeBlend.Get(), blendFactor, 0xFFFFFFFFU);
        Impl_->Context->OMSetDepthStencilState(Impl_->DepthStencil.Get(), 0);
        Impl_->Context->RSSetState(Impl_->Rasterizer.Get());
        Impl_->Context->IASetInputLayout(nullptr);
        Impl_->Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Impl_->Context->VSSetConstantBuffers(0, 1, &nullVsCb);
        Impl_->Context->VSSetShader(Impl_->FullscreenVS.Get(), nullptr, 0);
        Impl_->Context->PSSetShader(Impl_->ClassicCompositePS.Get(), nullptr, 0);
        if (!Impl_->SuppressTiming)
        {
            Impl_->GpuTimer.BeginPass(RenderPass::Composite);
        }
        Impl_->Context->Draw(3, 0);
        if (!Impl_->SuppressTiming)
        {
            Impl_->GpuTimer.EndPass(RenderPass::Composite);
        }
    }
    else if (settings.Bloom == BloomMode::SoftHdr)
    {
        if (!softZeroBloom)
        {
            const std::uint32_t halfW = Impl_->SoftTempTarget.Texture != nullptr ? Impl_->AllocatedHdrWidth / 2U : 0U;
            const std::uint32_t halfH = Impl_->AllocatedHdrHeight / 2U;
            const std::uint32_t hw = (halfW == 0U) ? 1U : halfW;
            const std::uint32_t hh = (halfH == 0U) ? 1U : halfH;
            const float halfWf = static_cast<float>(hw);
            const float halfHf = static_cast<float>(hh);
            const D3D11_VIEWPORT halfViewport{0.0F, 0.0F, halfWf, halfHf, 0.0F, 1.0F};
            ID3D11ShaderResourceView* nullSrv = nullptr;
            ID3D11ShaderResourceView* softTempSrv = Impl_->SoftTempTarget.Srv.Get();
            ID3D11ShaderResourceView* softBlurSrv = Impl_->SoftBlurTarget.Srv.Get();

            Impl_->Context->OMSetDepthStencilState(Impl_->DepthStencil.Get(), 0);
            Impl_->Context->RSSetState(Impl_->Rasterizer.Get());
            Impl_->Context->IASetInputLayout(nullptr);
            Impl_->Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            Impl_->Context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);
            Impl_->Context->VSSetConstantBuffers(0, 1, &nullVsCb);
            Impl_->Context->VSSetShader(Impl_->FullscreenVS.Get(), nullptr, 0);
            Impl_->Context->PSSetSamplers(0, 1, &linearSampler);

            // Stage 1: Soft prefilter + tent downsample (full HDR -> half SoftTempTarget).
            SoftPrefilterConstantsData preConstants{};
            preConstants.SourceSize[0] = targetW;
            preConstants.SourceSize[1] = targetH;
            preConstants.InvSourceSize[0] = 1.0F / targetW;
            preConstants.InvSourceSize[1] = 1.0F / targetH;
            preConstants.BloomThreshold = settings.BloomThreshold;
            preConstants.BloomKnee = kSoftBloomKnee;
            preConstants.OutputSize[0] = halfWf;
            preConstants.OutputSize[1] = halfHf;
            preConstants.InvOutputSize[0] = 1.0F / halfWf;
            preConstants.InvOutputSize[1] = 1.0F / halfHf;
            auto preMap = UploadConstantBuffer(Impl_->Context, Impl_->SoftPrefilterCB.Get(),
                &preConstants, sizeof(preConstants), "softPrefilterCB", Impl_->FaultContext);
            if (preMap.HasError()) return trackResult(preMap);

            Impl_->Context->PSSetShaderResources(0, 1, &nullSrv);
            Impl_->Context->RSSetViewports(1, &halfViewport);
            ID3D11RenderTargetView* tempRtv = Impl_->SoftTempTarget.Rtv.Get();
            Impl_->Context->OMSetRenderTargets(1, &tempRtv, nullptr);
            Impl_->Context->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFU);
            Impl_->Context->PSSetShaderResources(0, 1, &hdrSrv);
            ID3D11Buffer* preCb = Impl_->SoftPrefilterCB.Get();
            Impl_->Context->PSSetConstantBuffers(0, 1, &preCb);
            Impl_->Context->PSSetShader(Impl_->SoftPrefilterPS.Get(), nullptr, 0);
            if (!Impl_->SuppressTiming)
            {
                Impl_->GpuTimer.BeginPass(RenderPass::BloomPrefilter);
            }
            Impl_->Context->Draw(3, 0);
            if (!Impl_->SuppressTiming)
            {
                Impl_->GpuTimer.EndPass(RenderPass::BloomPrefilter);
            }

            // Stage 2: Horizontal blur (half SoftTempTarget -> half SoftBlurTarget).
            SoftBlurConstantsData blurConstants{};
            blurConstants.TexelSize[0] = 1.0F / halfWf;
            blurConstants.TexelSize[1] = 1.0F / halfHf;
            blurConstants.BloomSpread = (settings.BloomIntensity / 2.0F) * kSoftSpreadScale;
            blurConstants.Pad = 0.0F;
            auto blurMap = UploadConstantBuffer(Impl_->Context, Impl_->SoftBlurCB.Get(),
                &blurConstants, sizeof(blurConstants), "softBlurCB", Impl_->FaultContext);
            if (blurMap.HasError()) return trackResult(blurMap);

            Impl_->Context->PSSetShaderResources(0, 1, &nullSrv);
            ID3D11RenderTargetView* blurRtv = Impl_->SoftBlurTarget.Rtv.Get();
            Impl_->Context->OMSetRenderTargets(1, &blurRtv, nullptr);
            Impl_->Context->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFU);
            Impl_->Context->PSSetShaderResources(0, 1, &softTempSrv);
            ID3D11Buffer* blurCb = Impl_->SoftBlurCB.Get();
            Impl_->Context->PSSetConstantBuffers(0, 1, &blurCb);
            Impl_->Context->PSSetShader(Impl_->SoftBlurXPS.Get(), nullptr, 0);
            if (!Impl_->SuppressTiming)
            {
                Impl_->GpuTimer.BeginPass(RenderPass::HorizontalBlur);
            }
            Impl_->Context->Draw(3, 0);
            if (!Impl_->SuppressTiming)
            {
                Impl_->GpuTimer.EndPass(RenderPass::HorizontalBlur);
            }

            // Stage 3: Vertical blur (half SoftBlurTarget -> half SoftTempTarget; same blur CB values).
            Impl_->Context->PSSetShaderResources(0, 1, &nullSrv);
            Impl_->Context->OMSetRenderTargets(1, &tempRtv, nullptr);
            Impl_->Context->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFFU);
            Impl_->Context->PSSetShaderResources(0, 1, &softBlurSrv);
            Impl_->Context->PSSetShader(Impl_->SoftBlurYPS.Get(), nullptr, 0);
            if (!Impl_->SuppressTiming)
            {
                Impl_->GpuTimer.BeginPass(RenderPass::VerticalBlur);
            }
            Impl_->Context->Draw(3, 0);
            if (!Impl_->SuppressTiming)
            {
                Impl_->GpuTimer.EndPass(RenderPass::VerticalBlur);
            }
        }

        // Composite: Soft composite full HDR (t0) + bloom SRV (t1). When bloom skipped (BloomIntensity == 0)
        // bind finite hdrSrv at t1 so BloomTexture * BloomIntensity (0.0f) is exact 0 without sampling stale or
        // never-written SoftTempTarget; output transforms and preview factors still run in SoftComposite.
        ID3D11ShaderResourceView* softTempSrv = Impl_->SoftTempTarget.Srv.Get();
        Impl_->Context->OMSetDepthStencilState(Impl_->DepthStencil.Get(), 0);
        Impl_->Context->RSSetState(Impl_->Rasterizer.Get());
        Impl_->Context->IASetInputLayout(nullptr);
        Impl_->Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Impl_->Context->VSSetConstantBuffers(0, 1, &nullVsCb);
        Impl_->Context->VSSetShader(Impl_->FullscreenVS.Get(), nullptr, 0);
        Impl_->Context->PSSetSamplers(0, 1, &linearSampler);
        Impl_->Context->RSSetViewports(1, &viewport);
        Impl_->Context->OMSetRenderTargets(1, &callerRtv, nullptr);
        ID3D11ShaderResourceView* softCompositeSrvs[2] = {hdrSrv, softZeroBloom ? hdrSrv : softTempSrv};
        Impl_->Context->PSSetShaderResources(0, 2, softCompositeSrvs);
        Impl_->Context->PSSetConstantBuffers(0, 1, &compCb);
        Impl_->Context->OMSetBlendState(Impl_->CompositeBlend.Get(), blendFactor, 0xFFFFFFFFU);
        Impl_->Context->PSSetShader(Impl_->SoftCompositePS.Get(), nullptr, 0);
        if (!Impl_->SuppressTiming)
        {
            Impl_->GpuTimer.BeginPass(RenderPass::Composite);
        }
        Impl_->Context->Draw(3, 0);
        if (!Impl_->SuppressTiming)
        {
            Impl_->GpuTimer.EndPass(RenderPass::Composite);
        }
    }

    if (!Impl_->SuppressTiming)
    {
        Impl_->GpuTimer.EndGpuTimestamps();
    }

    const HRESULT removedHr = Impl_->Device->GetDeviceRemovedReason();
    if (FAILED(removedHr))
    {
        return trackResult(Result<None>::Failure(MakeHResultError(
            removedHr, "device", "D3D11 device removed during star render passes", true)));
    }

    if (!Impl_->SuppressVisibleCount)
    {
        auto computeVisibleCount = [&]()
        {
            std::uint64_t visible = 0;
            for (const StarRecord& star : Impl_->StoredCatalog.Stars())
            {
                const Vector3 rotated = RotateDirection(star.Direction, Impl_->CatalogRotation);
                if (ProjectStar(rotated, camera, settings, target.Width, target.Height).IsVisible)
                {
                    ++visible;
                }
            }
            Impl_->CachedVisibleCount = visible;
            Impl_->LastCountCamera = camera;
            Impl_->LastCountSettings = settings;
            Impl_->LastCountWidth = target.Width;
            Impl_->LastCountHeight = target.Height;
            Impl_->VisibleCountDirty = false;
        };

        const bool nonCameraChange = Impl_->VisibleCountDirty
            || !(Impl_->LastCountSettings == settings)
            || Impl_->LastCountWidth != target.Width
            || Impl_->LastCountHeight != target.Height;
        const bool cameraChanged = !(Impl_->LastCountCamera == camera);

        if (Impl_->VisibleCountMinIntervalMs <= 0.0)
        {
            if (nonCameraChange || cameraChanged)
            {
                computeVisibleCount();
            }
            Impl_->Statistics.VisibleCountValid = true;
        }
        else
        {
            const auto now = std::chrono::steady_clock::now();
            bool validNow = true;
            if (nonCameraChange || !Impl_->HasVisibleCountRefresh)
            {
                computeVisibleCount();
                Impl_->LastVisibleCountRefresh = now;
                Impl_->HasVisibleCountRefresh = true;
            }
            else if (cameraChanged)
            {
                const double elapsedMs =
                    std::chrono::duration<double, std::milli>(now - Impl_->LastVisibleCountRefresh).count();
                if (elapsedMs >= Impl_->VisibleCountMinIntervalMs)
                {
                    computeVisibleCount();
                    Impl_->LastVisibleCountRefresh = now;
                }
                else
                {
                    validNow = false;
                }
            }
            Impl_->Statistics.VisibleCountValid = validNow;
        }
    }

    Impl_->Statistics.FrameSequence += 1;
    Impl_->Statistics.TargetWidth = target.Width;
    Impl_->Statistics.TargetHeight = target.Height;
    Impl_->Statistics.CatalogStarCount = Impl_->CatalogCount;
    Impl_->Statistics.VisibleStarCount = Impl_->CachedVisibleCount;
    Impl_->Statistics.CountsValid = true;
    if (!Impl_->SuppressTiming)
    {
        Impl_->GpuTimer.CommitFrame(true);
        Impl_->GpuTimer.ApplyToStatistics(Impl_->Statistics);
    }

    stateScope.Restore();
    return Result<None>::Success();
}

Result<ImagePixels> D3D11Renderer::RenderCubemapFace(
    CubemapFace face,
    std::uint32_t faceSize,
    const RenderSettings& settings)
{
    D3D11RenderStateScope stateScope(Impl_->Context);
    auto trackResult = [this](Error error) -> Error
    {
        if (error.Code == ErrorCode::DeviceRemoved)
        {
            Impl_->DeviceLost = true;
            if (error.PlatformCode.has_value())
            {
                Impl_->DeviceLostPlatformCode = static_cast<long>(*error.PlatformCode);
            }
        }
        return error;
    };

    if (Impl_->DeviceLost)
    {
        return Result<ImagePixels>::Failure(
            MakeDeviceLostLatchedError(Impl_->DeviceLostPlatformCode));
    }

    const std::uint32_t faceIndex = static_cast<std::uint32_t>(face);
    if (faceIndex >= kCubemapBases.size())
    {
        return Result<ImagePixels>::Failure(MakeInvalidInputError(
            "face", "CubemapFace must be one of PositiveX..NegativeZ (0..5)"));
    }

    bool supportedSize = false;
    for (std::uint32_t size : kCubemapFaceSizes)
    {
        if (size == faceSize)
        {
            supportedSize = true;
            break;
        }
    }
    if (!supportedSize)
    {
        return Result<ImagePixels>::Failure(MakeInvalidInputError(
            "faceSize", "Cubemap face size must be 256, 512, 1024, 2048, or 4096"));
    }

    const auto settingsValidation = ValidateSettingsForRender(settings);
    if (settingsValidation.HasError())
    {
        return Result<ImagePixels>::Failure(settingsValidation.Error());
    }

    try
    {
        RenderTargetTextureResources savedHdr = std::move(Impl_->HdrTarget);
        RenderTargetTextureResources savedTemp = std::move(Impl_->SoftTempTarget);
        RenderTargetTextureResources savedBlur = std::move(Impl_->SoftBlurTarget);
        const std::uint32_t savedTargetW = Impl_->TargetWidth;
        const std::uint32_t savedTargetH = Impl_->TargetHeight;
        const std::uint32_t savedAllocW = Impl_->AllocatedHdrWidth;
        const std::uint32_t savedAllocH = Impl_->AllocatedHdrHeight;
        const bool savedHasGeometry = Impl_->HasTargetGeometry;
        const bool savedVisibleDirty = Impl_->VisibleCountDirty;
        const std::uint64_t savedCachedVisible = Impl_->CachedVisibleCount;
        const Camera savedLastCamera = Impl_->LastCountCamera;
        const RenderSettings savedLastSettings = Impl_->LastCountSettings;
        const std::uint32_t savedLastW = Impl_->LastCountWidth;
        const std::uint32_t savedLastH = Impl_->LastCountHeight;
        const std::chrono::steady_clock::time_point savedLastVisibleRefresh = Impl_->LastVisibleCountRefresh;
        const bool savedHasVisibleRefresh = Impl_->HasVisibleCountRefresh;
        const RenderStatistics savedStatistics = Impl_->Statistics;

        ScopeExitGuard restoreViewport([&]()
        {
            Impl_->HdrTarget = std::move(savedHdr);
            Impl_->SoftTempTarget = std::move(savedTemp);
            Impl_->SoftBlurTarget = std::move(savedBlur);
            Impl_->TargetWidth = savedTargetW;
            Impl_->TargetHeight = savedTargetH;
            Impl_->AllocatedHdrWidth = savedAllocW;
            Impl_->AllocatedHdrHeight = savedAllocH;
            Impl_->HasTargetGeometry = savedHasGeometry;
            Impl_->VisibleCountDirty = savedVisibleDirty;
            Impl_->CachedVisibleCount = savedCachedVisible;
            Impl_->LastCountCamera = savedLastCamera;
            Impl_->LastCountSettings = savedLastSettings;
            Impl_->LastCountWidth = savedLastW;
            Impl_->LastCountHeight = savedLastH;
            Impl_->LastVisibleCountRefresh = savedLastVisibleRefresh;
            Impl_->HasVisibleCountRefresh = savedHasVisibleRefresh;
            Impl_->Statistics = savedStatistics;
        });
        const bool wasTimingSuppressed = Impl_->SuppressTiming;
        Impl_->SuppressTiming = true;
        ScopeExitGuard timingSuppressGuard([&]()
        {
            Impl_->SuppressTiming = wasTimingSuppressed;
        });
        const bool wasVisibleCountSuppressed = Impl_->SuppressVisibleCount;
        Impl_->SuppressVisibleCount = true;
        ScopeExitGuard visibleCountSuppressGuard([&]()
        {
            Impl_->SuppressVisibleCount = wasVisibleCountSuppressed;
        });

        const auto resizeResult = ResizeTarget(faceSize, faceSize);
        if (resizeResult.HasError())
        {
            return Result<ImagePixels>::Failure(trackResult(resizeResult.Error()));
        }

        D3D11_TEXTURE2D_DESC faceDesc{};
        faceDesc.Width = faceSize;
        faceDesc.Height = faceSize;
        faceDesc.MipLevels = 1;
        faceDesc.ArraySize = 1;
        faceDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        faceDesc.SampleDesc.Count = 1;
        faceDesc.Usage = D3D11_USAGE_DEFAULT;
        faceDesc.BindFlags = D3D11_BIND_RENDER_TARGET;

        auto faceTexResult = D3D11ResourceFactory::CreateTexture2D(
            Impl_->Device, faceDesc, nullptr, "cubemap.faceTarget", Impl_->FaultContext);
        if (faceTexResult.HasError())
        {
            return Result<ImagePixels>::Failure(trackResult(faceTexResult.Error()));
        }
        ComPtr<ID3D11Texture2D> faceTex = std::move(faceTexResult).Value();

        auto faceRtvResult = D3D11ResourceFactory::CreateRenderTargetView(
            Impl_->Device, faceTex.Get(), nullptr, "cubemap.faceRtv", Impl_->FaultContext);
        if (faceRtvResult.HasError())
        {
            return Result<ImagePixels>::Failure(trackResult(faceRtvResult.Error()));
        }
        ComPtr<ID3D11RenderTargetView> faceRtv = std::move(faceRtvResult).Value();

        D3D11_TEXTURE2D_DESC stagingDesc = faceDesc;
        stagingDesc.Usage = D3D11_USAGE_STAGING;
        stagingDesc.BindFlags = 0;
        stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        auto stagingResult = D3D11ResourceFactory::CreateTexture2D(
            Impl_->Device, stagingDesc, nullptr, "cubemap.staging", Impl_->FaultContext);
        if (stagingResult.HasError())
        {
            return Result<ImagePixels>::Failure(trackResult(stagingResult.Error()));
        }
        ComPtr<ID3D11Texture2D> staging = std::move(stagingResult).Value();

        ImagePixels image{};
        image.Width = faceSize;
        image.Height = faceSize;
        image.Pixels.resize(static_cast<std::size_t>(faceSize) * static_cast<std::size_t>(faceSize) * 4U);

        const float clearColor[4] = {0.0F, 0.0F, 0.0F, 1.0F};
        Impl_->Context->ClearRenderTargetView(faceRtv.Get(), clearColor);

        const CubemapFaceBasis& basis = kCubemapBases[faceIndex];
        Camera faceCamera{};
        faceCamera.Right = basis.Right;
        faceCamera.Up = basis.Up;
        faceCamera.Forward = basis.Forward;
        faceCamera.VerticalFovRadians = std::numbers::pi_v<float> * 0.5F;

        const RenderTarget faceTarget{faceRtv.Get(), faceSize, faceSize};
        const auto renderResult = Render(faceCamera, settings, faceTarget);
        if (renderResult.HasError())
        {
            return Result<ImagePixels>::Failure(trackResult(renderResult.Error()));
        }

        Impl_->Context->CopyResource(staging.Get(), faceTex.Get());

        D3D11_MAPPED_SUBRESOURCE mapped{};
        HRESULT mapHr = S_OK;
        bool injectedMapFailure = false;
        if (Impl_->FaultContext != nullptr)
        {
            ++Impl_->FaultContext->StagingMapCalls;
            if (Impl_->FaultContext->StagingMapFailOnCall != 0U
                && Impl_->FaultContext->StagingMapCalls == Impl_->FaultContext->StagingMapFailOnCall)
            {
                mapHr = static_cast<HRESULT>(Impl_->FaultContext->StagingMapFailureHresult);
                injectedMapFailure = true;
            }
        }
        if (!injectedMapFailure)
        {
            mapHr = Impl_->Context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        }
        if (FAILED(mapHr) || mapped.pData == nullptr)
        {
            const HRESULT reasonHr = Impl_->Device->GetDeviceRemovedReason();
            const HRESULT codeHr = IsRemovalHResult(mapHr) ? mapHr
                : (IsRemovalHResult(reasonHr) ? reasonHr : mapHr);
            const HRESULT resolvedHr = FAILED(codeHr) ? codeHr : static_cast<HRESULT>(E_FAIL);
            const bool removed = IsRemovalHResult(resolvedHr) || FAILED(reasonHr);
            Error error(
                removed ? ErrorCode::DeviceRemoved : ErrorCode::ReadbackFailed,
                "Cubemap staging Map failed");
            error.Field = "staging";
            error.PlatformCode = static_cast<std::int64_t>(resolvedHr);
            return Result<ImagePixels>::Failure(trackResult(std::move(error)));
        }

        const std::size_t rowBytes = static_cast<std::size_t>(faceSize) * 4U * sizeof(float);
        for (std::uint32_t y = 0; y < faceSize; ++y)
        {
            const auto* src = static_cast<const std::uint8_t*>(mapped.pData)
                + static_cast<std::size_t>(y) * mapped.RowPitch;
            auto* dst = reinterpret_cast<std::uint8_t*>(image.Pixels.data())
                + static_cast<std::size_t>(y) * rowBytes;
            std::memcpy(dst, src, rowBytes);
        }
        Impl_->Context->Unmap(staging.Get(), 0);

        return Result<ImagePixels>::Success(std::move(image));
    }
    catch (const std::bad_alloc&)
    {
        Error error(ErrorCode::ReadbackFailed, "Cubemap readback pixel buffer allocation failed");
        error.Field = "pixels";
        return Result<ImagePixels>::Failure(std::move(error));
    }
}

Result<None> D3D11Renderer::SetMinimumVisibleCountRefreshInterval(double intervalMs)
{
    if (!std::isfinite(intervalMs) || intervalMs < 0.0)
    {
        return Result<None>::Failure(MakeInvalidInputError(
            "minimumVisibleCountRefreshIntervalMs",
            "Visible-count minimum refresh interval must be finite and nonnegative milliseconds"));
    }
    if (Impl_->VisibleCountMinIntervalMs != intervalMs)
    {
        Impl_->VisibleCountMinIntervalMs = intervalMs;
        Impl_->VisibleCountDirty = true;
        Impl_->Statistics.VisibleCountValid = false;
    }
    return Result<None>::Success();
}

double D3D11Renderer::GetMinimumVisibleCountRefreshInterval() const noexcept
{
    return Impl_->VisibleCountMinIntervalMs;
}

RenderStatistics D3D11Renderer::GetStatistics() const noexcept
{
    return Impl_->Statistics;
}

void D3D11Renderer::SetGpuTimingEnabled(bool enabled) noexcept
{
    Impl_->GpuTimer.SetEnabled(enabled);
    Impl_->GpuTimer.ApplyToStatistics(Impl_->Statistics);
}

bool D3D11Renderer::IsGpuTimingEnabled() const noexcept
{
    return Impl_->GpuTimer.IsEnabled();
}

void D3D11Renderer::ResetStatistics() noexcept
{
    Impl_->GpuTimer.Reset();
    Impl_->Statistics = RenderStatistics{};
    Impl_->VisibleCountDirty = true;
    Impl_->HasVisibleCountRefresh = false;
}
}
