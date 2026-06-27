#pragma once

#include <windows.h>

#include <winrt/Windows.UI.Composition.h>

namespace win32acrylic
{
struct Color
{
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;
};

enum class AcrylicMaterial
{
    Acrylic,
    LegacyAcrylic,
    Mica,
};

enum class BackdropSource
{
    Backdrop,
    HostBackdrop,
};

struct AcrylicBrushOptions
{
    AcrylicMaterial material = AcrylicMaterial::Acrylic;
    BackdropSource backdropSource = BackdropSource::Backdrop;
    Color tintColor{0.125f, 0.125f, 0.125f, 0.4f};
    Color luminosityColor{0.125f, 0.125f, 0.125f, 0.8f};
    float blurAmount = 80.0f;
    float legacyBlurAmount = 30.0f;
    float saturation = 1.25f;
    float noiseOpacity = 0.02f;
    UINT32 noiseSize = 256;
};

HRESULT CreateAcrylicBrush(
    winrt::Windows::UI::Composition::Compositor const& compositor,
    AcrylicBrushOptions const& options,
    winrt::Windows::UI::Composition::CompositionBrush& brush) noexcept;

winrt::Windows::UI::Composition::CompositionBrush CreateAcrylicBrush(
    winrt::Windows::UI::Composition::Compositor const& compositor,
    AcrylicBrushOptions const& options = {});
}
