#include <win32acrylic/composition_acrylic.h>

#include "winrt.h"
#include "BlendEffect.h"
#include "BorderEffect.h"
#include "ColorSourceEffect.h"
#include "CompositeEffect.h"
#include "GaussianBlurEffect.h"
#include "SaturationEffect.h"

#include <winrt/base.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace win32acrylic
{
namespace
{
D2D1_COLOR_F ToD2DColor(Color color)
{
    return {color.r, color.g, color.b, color.a};
}

class CompositionDeviceResources
{
public:
    CompositionDeviceResources(ICompositor* compositor)
    {
        const UINT baseCreationFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_SINGLETHREADED;
        UINT creationFlags = baseCreationFlags;
#if defined(_DEBUG)
        creationFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

        D3D_FEATURE_LEVEL featureLevels[] = {
            D3D_FEATURE_LEVEL_11_1,
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0,
            D3D_FEATURE_LEVEL_9_3,
            D3D_FEATURE_LEVEL_9_2,
            D3D_FEATURE_LEVEL_9_1,
        };

        HRESULT hr = D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            creationFlags,
            featureLevels,
            ARRAYSIZE(featureLevels),
            D3D11_SDK_VERSION,
            &d3dDevice_,
            nullptr,
            nullptr);

#if defined(_DEBUG)
        if (FAILED(hr) && (creationFlags & D3D11_CREATE_DEVICE_DEBUG))
        {
            hr = D3D11CreateDevice(
                nullptr,
                D3D_DRIVER_TYPE_HARDWARE,
                nullptr,
                baseCreationFlags,
                featureLevels,
                ARRAYSIZE(featureLevels),
                D3D11_SDK_VERSION,
                &d3dDevice_,
                nullptr,
                nullptr);
        }
#endif

        ThrowIfFailed(hr);

        ThrowIfFailed(d3dDevice_.As(&dxgiDevice_));
        ThrowIfFailed(D2D1CreateDevice(
            dxgiDevice_.Get(),
            D2D1_CREATION_PROPERTIES{
                D2D1_THREADING_MODE_SINGLE_THREADED,
                D2D1_DEBUG_LEVEL_NONE,
                D2D1_DEVICE_CONTEXT_OPTIONS_NONE},
            &d2dDevice_));

        ThrowIfFailed(TryAs<ICompositorInterop>(compositor)->CreateGraphicsDevice(d2dDevice_.Get(), &compositionDevice_));
    }

    ICompositionGraphicsDevice* CompositionDevice() const
    {
        return compositionDevice_.Get();
    }

private:
    ComPtr<ICompositionGraphicsDevice> compositionDevice_{nullptr};
    ComPtr<ID3D11Device> d3dDevice_{nullptr};
    ComPtr<IDXGIDevice> dxgiDevice_{nullptr};
    ComPtr<ID2D1Device> d2dDevice_{nullptr};
};

uint32_t NextNoiseValue(uint32_t& state)
{
    state = state * 1664525u + 1013904223u;
    return (state >> 24) & 0xFFu;
}

ComPtr<ICompositionSurfaceBrush> CreateNoiseBrush(
    ICompositor* compositor,
    ICompositionGraphicsDevice* compositionDevice,
    UINT32 requestedSize,
    float requestedOpacity)
{
    const UINT32 size = std::clamp(requestedSize, 16u, 1024u);
    const float opacity = std::clamp(requestedOpacity, 0.0f, 1.0f);
    const uint8_t alpha = static_cast<uint8_t>(opacity * 255.0f);

    ComPtr<ICompositionDrawingSurface> compositionSurface{nullptr};
    ThrowIfFailed(compositionDevice->CreateDrawingSurface(
        {static_cast<float>(size), static_cast<float>(size)},
        DirectXPixelFormat::DirectXPixelFormat_B8G8R8A8UIntNormalized,
        DirectXAlphaMode::DirectXAlphaMode_Premultiplied,
        &compositionSurface));

    ComPtr<ICompositionSurfaceBrush> surfaceBrush{nullptr};
    ThrowIfFailed(compositor->CreateSurfaceBrushWithSurface(TryAs<ICompositionSurface>(compositionSurface).Get(), &surfaceBrush));

    std::vector<uint32_t> pixels(size * size);
    uint32_t state = 0x6d2b79f5u;
    for (auto& pixel : pixels)
    {
        const uint8_t value = static_cast<uint8_t>(NextNoiseValue(state));
        const uint8_t premultipliedValue = static_cast<uint8_t>((static_cast<uint32_t>(value) * alpha) / 255u);
        pixel = (static_cast<uint32_t>(alpha) << 24) |
                (static_cast<uint32_t>(premultipliedValue) << 16) |
                (static_cast<uint32_t>(premultipliedValue) << 8) |
                premultipliedValue;
    }

    auto surfaceInterop = TryAs<ICompositionDrawingSurfaceInterop>(compositionSurface);
    POINT offset{};
    ComPtr<ID2D1DeviceContext> d2dContext{nullptr};
    ThrowIfFailed(surfaceInterop->BeginDraw(nullptr, IID_PPV_ARGS(&d2dContext), &offset));

    d2dContext->Clear();
    ComPtr<ID2D1Bitmap1> d2dBitmap{nullptr};
    ThrowIfFailed(d2dContext->CreateBitmap(
        D2D1::SizeU(size, size),
        pixels.data(),
        size * sizeof(uint32_t),
        D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
        &d2dBitmap));
    d2dContext->DrawBitmap(d2dBitmap.Get());

    ThrowIfFailed(surfaceInterop->EndDraw());

    ThrowIfFailed(surfaceBrush->put_HorizontalAlignmentRatio(0.0f));
    ThrowIfFailed(surfaceBrush->put_VerticalAlignmentRatio(0.0f));
    ThrowIfFailed(surfaceBrush->put_Stretch(ABI::Windows::UI::Composition::CompositionStretch_None));
    return surfaceBrush;
}

ComPtr<ICompositionEffectBrush> CreateEffectBrush(ICompositor* compositor, IGraphicsEffect* graphicsEffect)
{
    ComPtr<ICompositionEffectFactory> effectFactory{nullptr};
    ThrowIfFailed(compositor->CreateEffectFactory(graphicsEffect, &effectFactory));

    ComPtr<ICompositionEffectBrush> effectBrush{nullptr};
    ThrowIfFailed(effectFactory->CreateBrush(&effectBrush));
    return effectBrush;
}

ComPtr<ICompositionBrush> CreateBackdropInputBrush(ICompositor* compositor, BackdropSource source)
{
    ComPtr<ICompositionBackdropBrush> backdropBrush{nullptr};
    if (source == BackdropSource::HostBackdrop)
    {
        ThrowIfFailed(TryAs<ICompositor3>(compositor)->CreateHostBackdropBrush(&backdropBrush));
    }
    else
    {
        ThrowIfFailed(TryAs<ICompositor2>(compositor)->CreateBackdropBrush(&backdropBrush));
    }
    return TryAs<ICompositionBrush>(backdropBrush);
}

ComPtr<ICompositionBrush> CreateAcrylicEffectBrush(
    ICompositor* compositor,
    CompositionDeviceResources& resources,
    AcrylicBrushOptions const& options)
{
    auto borderEffect = Make<BorderEffect>();
    borderEffect->SetExtendX(D2D1_BORDER_EDGE_MODE_WRAP);
    borderEffect->SetExtendY(D2D1_BORDER_EDGE_MODE_WRAP);
    borderEffect->SetInput(CompositionEffectSource(HStringReference(L"Noise").Get()));

    auto blurEffect = Make<GaussianBlurEffect>();
    blurEffect->put_Name(HStringReference(L"Blur").Get());
    blurEffect->SetBlurAmount(options.blurAmount);
    blurEffect->SetBorderMode(D2D1_BORDER_MODE_HARD);
    blurEffect->SetInput(CompositionEffectSource(HStringReference(L"Backdrop").Get()));

    auto tintColorEffect = Make<ColorSourceEffect>();
    tintColorEffect->put_Name(HStringReference(L"TintColor").Get());
    tintColorEffect->SetColor(ToD2DColor(options.tintColor));

    auto luminosityColorEffect = Make<ColorSourceEffect>();
    luminosityColorEffect->put_Name(HStringReference(L"LuminosityColor").Get());
    luminosityColorEffect->SetColor(ToD2DColor(options.luminosityColor));

    auto luminosityBlendEffect = Make<BlendEffect>();
    luminosityBlendEffect->SetBlendMode(D2D1_BLEND_MODE_COLOR);
    luminosityBlendEffect->SetBackground(blurEffect.Get());
    luminosityBlendEffect->SetForeground(luminosityColorEffect.Get());

    auto colorBlendEffect = Make<BlendEffect>();
    colorBlendEffect->SetBlendMode(D2D1_BLEND_MODE_LUMINOSITY);
    colorBlendEffect->SetBackground(luminosityBlendEffect.Get());
    colorBlendEffect->SetForeground(tintColorEffect.Get());

    auto noiseBlendEffect = Make<BlendEffect>();
    noiseBlendEffect->SetBlendMode(D2D1_BLEND_MODE_MULTIPLY);
    noiseBlendEffect->SetBackground(colorBlendEffect.Get());
    noiseBlendEffect->SetForeground(borderEffect.Get());

    auto effectBrush = CreateEffectBrush(compositor, noiseBlendEffect.Get());

    auto backdropBrush = CreateBackdropInputBrush(compositor, options.backdropSource);
    auto surfaceBrush = CreateNoiseBrush(compositor, resources.CompositionDevice(), options.noiseSize, options.noiseOpacity);

    ThrowIfFailed(effectBrush->SetSourceParameter(HStringReference(L"Noise").Get(), TryAs<ICompositionBrush>(surfaceBrush).Get()));
    ThrowIfFailed(effectBrush->SetSourceParameter(HStringReference(L"Backdrop").Get(), backdropBrush.Get()));
    return TryAs<ICompositionBrush>(effectBrush);
}

ComPtr<ICompositionBrush> CreateLegacyAcrylicEffectBrush(
    ICompositor* compositor,
    CompositionDeviceResources& resources,
    AcrylicBrushOptions const& options)
{
    auto borderEffect = Make<BorderEffect>();
    borderEffect->SetExtendX(D2D1_BORDER_EDGE_MODE_WRAP);
    borderEffect->SetExtendY(D2D1_BORDER_EDGE_MODE_WRAP);
    borderEffect->SetInput(CompositionEffectSource(HStringReference(L"Noise").Get()));

    auto blurEffect = Make<GaussianBlurEffect>();
    blurEffect->put_Name(HStringReference(L"Blur").Get());
    blurEffect->SetBlurAmount(options.legacyBlurAmount);
    blurEffect->SetBorderMode(D2D1_BORDER_MODE_HARD);
    blurEffect->SetInput(CompositionEffectSource(HStringReference(L"Backdrop").Get()));

    auto saturationEffect = Make<SaturationEffect>();
    saturationEffect->put_Name(HStringReference(L"Saturation").Get());
    saturationEffect->SetSaturation(options.saturation);
    saturationEffect->SetInput(blurEffect.Get());

    auto tintColorEffect = Make<ColorSourceEffect>();
    tintColorEffect->put_Name(HStringReference(L"TintColor").Get());
    tintColorEffect->SetColor(ToD2DColor(options.tintColor));

    auto exclusionColorEffect = Make<ColorSourceEffect>();
    exclusionColorEffect->put_Name(HStringReference(L"ExclusionColor").Get());
    exclusionColorEffect->SetColor(ToD2DColor(options.luminosityColor));

    auto blendEffectInner = Make<BlendEffect>();
    blendEffectInner->SetBlendMode(D2D1_BLEND_MODE_EXCLUSION);
    blendEffectInner->SetBackground(saturationEffect.Get());
    blendEffectInner->SetForeground(exclusionColorEffect.Get());

    auto compositeStepEffect = Make<CompositeStepEffect>();
    compositeStepEffect->SetCompositeMode(D2D1_COMPOSITE_MODE_SOURCE_OVER);
    compositeStepEffect->SetDestination(blendEffectInner.Get());
    compositeStepEffect->SetSource(tintColorEffect.Get());

    auto noiseBlendEffect = Make<BlendEffect>();
    noiseBlendEffect->SetBlendMode(D2D1_BLEND_MODE_MULTIPLY);
    noiseBlendEffect->SetBackground(compositeStepEffect.Get());
    noiseBlendEffect->SetForeground(borderEffect.Get());

    auto effectBrush = CreateEffectBrush(compositor, noiseBlendEffect.Get());

    auto backdropBrush = CreateBackdropInputBrush(compositor, options.backdropSource);
    auto surfaceBrush = CreateNoiseBrush(compositor, resources.CompositionDevice(), options.noiseSize, options.noiseOpacity);

    ThrowIfFailed(effectBrush->SetSourceParameter(HStringReference(L"Noise").Get(), TryAs<ICompositionBrush>(surfaceBrush).Get()));
    ThrowIfFailed(effectBrush->SetSourceParameter(HStringReference(L"Backdrop").Get(), backdropBrush.Get()));
    return TryAs<ICompositionBrush>(effectBrush);
}

ComPtr<ICompositionBrush> CreateMicaEffectBrush(
    ICompositor* compositor,
    CompositionDeviceResources& resources,
    AcrylicBrushOptions const& options)
{
    auto borderEffect = Make<BorderEffect>();
    borderEffect->SetExtendX(D2D1_BORDER_EDGE_MODE_WRAP);
    borderEffect->SetExtendY(D2D1_BORDER_EDGE_MODE_WRAP);
    borderEffect->SetInput(CompositionEffectSource(HStringReference(L"Noise").Get()));

    auto tintColorEffect = Make<ColorSourceEffect>();
    tintColorEffect->put_Name(HStringReference(L"TintColor").Get());
    tintColorEffect->SetColor(ToD2DColor(options.tintColor));

    auto luminosityColorEffect = Make<ColorSourceEffect>();
    luminosityColorEffect->put_Name(HStringReference(L"LuminosityColor").Get());
    luminosityColorEffect->SetColor(ToD2DColor(options.luminosityColor));

    auto luminosityBlendEffect = Make<BlendEffect>();
    luminosityBlendEffect->SetBlendMode(D2D1_BLEND_MODE_COLOR);
    luminosityBlendEffect->SetBackground(CompositionEffectSource(HStringReference(L"BlurredWallpaperBackdrop").Get()));
    luminosityBlendEffect->SetForeground(luminosityColorEffect.Get());

    auto colorBlendEffect = Make<BlendEffect>();
    colorBlendEffect->SetBlendMode(D2D1_BLEND_MODE_LUMINOSITY);
    colorBlendEffect->SetBackground(luminosityBlendEffect.Get());
    colorBlendEffect->SetForeground(tintColorEffect.Get());

    auto noiseBlendEffect = Make<BlendEffect>();
    noiseBlendEffect->SetBlendMode(D2D1_BLEND_MODE_MULTIPLY);
    noiseBlendEffect->SetBackground(colorBlendEffect.Get());
    noiseBlendEffect->SetForeground(borderEffect.Get());

    auto effectBrush = CreateEffectBrush(compositor, noiseBlendEffect.Get());

    ComPtr<ICompositionBackdropBrush> blurredWallpaperBackdrop{nullptr};
    ThrowIfFailed(TryAs<ICompositorWithBlurredWallpaperBackdropBrush>(compositor)->TryCreateBlurredWallpaperBackdropBrush(&blurredWallpaperBackdrop));
    auto surfaceBrush = CreateNoiseBrush(compositor, resources.CompositionDevice(), options.noiseSize, options.noiseOpacity);

    ThrowIfFailed(effectBrush->SetSourceParameter(HStringReference(L"Noise").Get(), TryAs<ICompositionBrush>(surfaceBrush).Get()));
    ThrowIfFailed(effectBrush->SetSourceParameter(HStringReference(L"BlurredWallpaperBackdrop").Get(), TryAs<ICompositionBrush>(blurredWallpaperBackdrop).Get()));
    return TryAs<ICompositionBrush>(effectBrush);
}
}

HRESULT CreateAcrylicBrush(
    winrt::Windows::UI::Composition::Compositor const& compositor,
    AcrylicBrushOptions const& options,
    winrt::Windows::UI::Composition::CompositionBrush& brush) noexcept
{
    brush = nullptr;
    if (!compositor)
    {
        return E_INVALIDARG;
    }

    try
    {
        auto* compositorAbi = reinterpret_cast<ICompositor*>(winrt::get_abi(compositor));
        CompositionDeviceResources resources{compositorAbi};

        ComPtr<ICompositionBrush> nativeBrush{nullptr};
        switch (options.material)
        {
        case AcrylicMaterial::LegacyAcrylic:
            nativeBrush = CreateLegacyAcrylicEffectBrush(compositorAbi, resources, options);
            break;
        case AcrylicMaterial::Mica:
            nativeBrush = CreateMicaEffectBrush(compositorAbi, resources, options);
            break;
        case AcrylicMaterial::Acrylic:
        default:
            nativeBrush = CreateAcrylicEffectBrush(compositorAbi, resources, options);
            break;
        }

        winrt::Windows::UI::Composition::CompositionBrush projectedBrush{nullptr};
        winrt::copy_from_abi(projectedBrush, nativeBrush.Get());
        brush = projectedBrush;
        return S_OK;
    }
    catch (HRESULT hr)
    {
        return hr;
    }
    catch (winrt::hresult_error const& error)
    {
        return error.code();
    }
    catch (...)
    {
        return E_FAIL;
    }
}

winrt::Windows::UI::Composition::CompositionBrush CreateAcrylicBrush(
    winrt::Windows::UI::Composition::Compositor const& compositor,
    AcrylicBrushOptions const& options)
{
    winrt::Windows::UI::Composition::CompositionBrush brush{nullptr};
    const HRESULT hr = CreateAcrylicBrush(compositor, options, brush);
    if (FAILED(hr))
    {
        winrt::throw_hresult(hr);
    }
    return brush;
}
}
