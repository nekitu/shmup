#pragma once
#include "horus.h"

struct SDL_Window;

namespace editor
{
struct GpuTexture;

struct Platform
{
	static void initialize(hui::Services& services, SDL_Window* window);
	static void shutdown(hui::Services& services);
	static hui::HNativeWindow mainWindow();
	static void setActive(bool active);
	static void clearPendingEvents();
};

GpuTexture* createGpuTexture(const hui::ImageData& image);
void destroyGpuTexture(GpuTexture* texture);
hui::HTexture getGpuTextureHandle(GpuTexture* texture);
}
