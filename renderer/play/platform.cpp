// SPDX-License-Identifier: GPL-3.0-or-later
#include "Platform.h"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <semaphore>
#include <thread>

namespace melonDS::Platform {
void Log(LogLevel level, const char *fmt, ...) {
    if (level < Warn) {
        return;
    }
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
}
struct Mutex {
    std::mutex m;
};
Mutex *Mutex_Create() {
    return new Mutex;
}
void Mutex_Free(Mutex *p) {
    delete p;
}
void Mutex_Lock(Mutex *p) {
    p->m.lock();
}
void Mutex_Unlock(Mutex *p) {
    p->m.unlock();
}
bool Mutex_TryLock(Mutex *p) {
    return p->m.try_lock();
}
struct Semaphore {
    std::counting_semaphore<> s{0};
};
Semaphore *Semaphore_Create() {
    return new Semaphore;
}
void Semaphore_Free(Semaphore *p) {
    delete p;
}
void Semaphore_Reset(Semaphore *p) {
    while (p->s.try_acquire()) {
    }
}
void Semaphore_Wait(Semaphore *p) {
    p->s.acquire();
}
bool Semaphore_TryWait(Semaphore *p, int ms) {
    return p->s.try_acquire_for(std::chrono::milliseconds(ms));
}
void Semaphore_Post(Semaphore *p, int n) {
    p->s.release(n);
}
struct Thread {
    std::thread t;
};
Thread *Thread_Create(std::function<void()> fn) {
    return new Thread{std::thread(std::move(fn))};
}
void Thread_Wait(Thread *p) {
    if (p->t.joinable()) {
        p->t.join();
    }
}
void Thread_Free(Thread *p) {
    Thread_Wait(p);
    delete p;
}
void Sleep(u64 us) {
    std::this_thread::sleep_for(std::chrono::microseconds(us));
}
u64 GetUSCount() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
u64 GetMSCount() {
    return GetUSCount() / 1000;
}
void WriteNDSSave(const u8 *, u32, u32, u32, void *userdata) {
    if (userdata) {
        *static_cast<bool *>(userdata) = true;
    }
}

// Single-player DS only. Cartridges and saves live in frontend-owned
// memory. The core has no host filesystem, networking or add-on access.
void SignalStop(StopReason reason, void *userdata) {}
FileHandle *OpenFile(const std::string &path, FileMode mode) {
    return {};
}
FileHandle *OpenLocalFile(const std::string &path, FileMode mode) {
    return {};
}
bool FileExists(const std::string &name) {
    return {};
}
bool LocalFileExists(const std::string &name) {
    return {};
}
bool CheckFileWritable(const std::string &filepath) {
    return {};
}
bool CheckLocalFileWritable(const std::string &filepath) {
    return {};
}
bool CloseFile(FileHandle *file) {
    return {};
}
bool IsEndOfFile(FileHandle *file) {
    return {};
}
bool FileReadLine(char *str, int count, FileHandle *file) {
    return {};
}
u64 FilePosition(FileHandle *file) {
    return {};
}
bool FileSeek(FileHandle *file, s64 offset, FileSeekOrigin origin) {
    return {};
}
void FileRewind(FileHandle *file) {}
u64 FileRead(void *data, u64 size, u64 count, FileHandle *file) {
    return {};
}
bool FileFlush(FileHandle *file) {
    return {};
}
u64 FileWrite(const void *data, u64 size, u64 count, FileHandle *file) {
    return {};
}
u64 FileWriteFormatted(FileHandle *file, const char *fmt, ...) {
    return {};
}
u64 FileLength(FileHandle *file) {
    return {};
}
void WriteGBASave(const u8 *savedata, u32 savelen, u32 writeoffset, u32 writelen, void *userdata) {}
void WriteFirmware(const Firmware &firmware, u32 writeoffset, u32 writelen, void *userdata) {}
void WriteDateTime(int year, int month, int day, int hour, int minute, int second, void *userdata) {}
void MP_Begin(void *userdata) {}
void MP_End(void *userdata) {}
int MP_SendPacket(u8 *data, int len, u64 timestamp, void *userdata) {
    return {};
}
int MP_RecvPacket(u8 *data, u64 *timestamp, void *userdata) {
    return {};
}
int MP_SendCmd(u8 *data, int len, u64 timestamp, void *userdata) {
    return {};
}
int MP_SendReply(u8 *data, int len, u64 timestamp, u16 aid, void *userdata) {
    return {};
}
int MP_SendAck(u8 *data, int len, u64 timestamp, void *userdata) {
    return {};
}
int MP_RecvHostPacket(u8 *data, u64 *timestamp, void *userdata) {
    return {};
}
u16 MP_RecvReplies(u8 *data, u64 timestamp, u16 aidmask, void *userdata) {
    return {};
}
int Net_SendPacket(u8 *data, int len, void *userdata) {
    return {};
}
int Net_RecvPacket(u8 *data, void *userdata) {
    return {};
}
void Camera_Start(int num, void *userdata) {}
void Camera_Stop(int num, void *userdata) {}
void Camera_CaptureFrame(int num, u32 *frame, int width, int height, bool yuv, void *userdata) {}
void Mic_Start(void *userdata) {}
void Mic_Stop(void *userdata) {}
int Mic_ReadInput(s16 *data, int maxlength, void *userdata) {
    return {};
}
AACDecoder *AAC_Init() {
    return {};
}
void AAC_DeInit(AACDecoder *dec) {}
bool AAC_Configure(AACDecoder *dec, int frequency, int channels) {
    return {};
}
bool AAC_DecodeFrame(AACDecoder *dec, const void *input, int inputlen, void *output, int outputlen) {
    return {};
}
bool Addon_KeyDown(KeyType type, void *userdata) {
    return {};
}
void Addon_RumbleStart(u32 len, void *userdata) {}
void Addon_RumbleStop(void *userdata) {}
float Addon_MotionQuery(MotionQueryType type, void *userdata) {
    return {};
}
DynamicLibrary *DynamicLibrary_Load(const char *lib) {
    return {};
}
void DynamicLibrary_Unload(DynamicLibrary *lib) {}
void *DynamicLibrary_LoadFunction(DynamicLibrary *lib, const char *name) {
    return {};
}
} // namespace melonDS::Platform
