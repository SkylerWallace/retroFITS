#pragma once

#include <cstddef>
#include <string_view>

namespace native_portrait {

using Dispatch = void (*)(void*, void*, void*);
using LoadMesh = void* (*)(const char*);
using LoadAsset = void* (*)(const wchar_t*);
using Logger = void (*)(const char*);

// Called by the worker. All Unreal object access happens on the game thread.
constexpr unsigned residentLimit = 8;
struct Light {
    float front, side, height;
    float tilt, turn, roll;
    float intensity, kelvin, radius;
    float red, green, blue;
    unsigned shadows;
};
unsigned StageShot(unsigned slot, const char* mesh, const char* character, const wchar_t* directory,
                   std::size_t directoryLength, unsigned studioLighting, double* titleWaitSeconds);
unsigned Render(unsigned slot, const Light* lights, std::size_t lightCount, int captureSize,
                unsigned nightGrade, unsigned studioLighting);
void ReportProgress(std::size_t total, std::size_t finished, std::size_t failed);
void Pump(Dispatch dispatch, LoadMesh loadMesh, LoadAsset loadAsset, Logger log);
void EnablePrivateScreenshotPaths();
const wchar_t* TakePrivateScreenshotPath();
bool SuppressScreenshotNotification();
bool BlocksGameInput();
bool ReadyToFinishBatch();
void FinishBatch(Logger log);
void* LoadTexture(const wchar_t* filename, std::size_t length, Dispatch dispatch, Logger log);
void* LoadEmbeddedTexture(std::string_view png, Dispatch dispatch, Logger log, void* worldContext = nullptr);

}
