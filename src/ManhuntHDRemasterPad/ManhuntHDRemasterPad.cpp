// ManhuntHDRemasterPad.cpp - Win32 (x86) ASI Plugin for Manhunt HD Remaster v2.1.0.0
// Loaded via Ultimate ASI Loader (dinput8.dll) from scripts\ManhuntHDRemasterPad.asi
// No static modification of manhunt.exe; all hooks verified at runtime before patching.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <d3d8.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <algorithm>
#include <string>

namespace mh {

// Verified Manhunt Steam/Exepatch x86 addresses
static constexpr uintptr_t ADDR_GetActionState       = 0x00461C00; // int __cdecl(int actionId, int isHeld)
static constexpr uintptr_t ADDR_EnterFreeLookCall    = 0x00462994; // E8 27 F9 FF FF -> call 0x004622C0 (EnterFirstPersonFreeLook)
static constexpr uintptr_t ADDR_IsPadConnected       = 0x00492580; // int __cdecl()
static constexpr uintptr_t ADDR_GameFrameCall        = 0x004BDD20; // E8 8B A1 01 00 -> call 0x004D7EB0 (60Hz frame-gated tick!)
static constexpr uintptr_t ADDR_RowBox               = 0x005D55C0; // int __cdecl(const wchar_t*, float, float, float, float, int)
static constexpr uintptr_t ADDR_MenuText             = 0x005D5B30; // void __cdecl(const wchar_t*, float, float, float, float)
static constexpr uintptr_t ADDR_MenuDraw             = 0x005D7070; // void __cdecl() CMenuManager::UpdateAndDraw
static constexpr uintptr_t ADDR_MenuUp               = 0x005D8A10; // int __cdecl() (key 0x3FB = UP)
static constexpr uintptr_t ADDR_MenuDown             = 0x005D8AA0; // int __cdecl() (key 0x3FC = DOWN)
static constexpr uintptr_t ADDR_MenuLeft             = 0x005D8890; // int __cdecl() (key 0x3FD = LEFT)
static constexpr uintptr_t ADDR_MenuRight            = 0x005D8950; // int __cdecl() (key 0x3FE = RIGHT)
static constexpr uintptr_t ADDR_MenuConfirm          = 0x005D8B30; // int __cdecl()
static constexpr uintptr_t ADDR_MenuBack             = 0x005D8C60; // int __cdecl()
static constexpr uintptr_t ADDR_CFontPrintString     = 0x005E5980; // void __cdecl(const wchar_t* str, ...)
static constexpr uintptr_t ADDR_ControlsMenuUpdate   = 0x005FEC30; // int __cdecl() CFEP_SettingsControls::Update
static constexpr uintptr_t ADDR_ControlsMenuDraw     = 0x005FEDD0; // int __cdecl() CFEP_SettingsControls::Draw
static constexpr uintptr_t ADDR_ControlsUpWrapByte   = 0x005FEC4D; // byte 0x03 -> 0x04
static constexpr uintptr_t ADDR_ControlsDownWrapByte = 0x005FEC61; // byte 0x04 -> 0x05

// Verified Manhunt CPad, Mouse, Keyboard, RenderWare D3D8 & Menu globals
static volatile float*    const g_pPadLeftX          = (volatile float*)   0x00725674;
static volatile float*    const g_pPadLeftY          = (volatile float*)   0x00725678;
static volatile float*    const g_pPadRightX         = (volatile float*)   0x0072567C;
static volatile float*    const g_pPadRightY         = (volatile float*)   0x00725680;
static volatile uint32_t* const g_pPadButtonsCurr    = (volatile uint32_t*)0x00725684;
static volatile uint32_t* const g_pPadButtonsPrev    = (volatile uint32_t*)0x00725688;
static volatile float*    const g_pMouseDeltaX       = (volatile float*)   0x0072568C; // Real engine 3rd-person mouse dx!
static volatile float*    const g_pMouseDeltaY       = (volatile float*)   0x00725690; // Real engine 3rd-person mouse dy!
static volatile uint32_t* const g_pMouseButtons      = (volatile uint32_t*)0x00725694;
static constexpr uintptr_t      ADDR_KeyboardSlots   = 0x00725698;                     // 10 slots * 12 bytes (keycode != 0xFF when down)
static volatile uint32_t* const g_pInputEnabled      = (volatile uint32_t*)0x00725710;
static volatile int32_t*  const g_pCurrentMenuId     = (volatile int32_t*) 0x007C86F8; // -1=in-game, 7=Main, 8=Pause, 10=Settings, 18=Controls
static volatile float*    const g_pMenuRowX          = (volatile float*)   0x007C8718;
static volatile float*    const g_pMenuRowScaleX     = (volatile float*)   0x007C8720;
static volatile float*    const g_pMenuRowScaleY     = (volatile float*)   0x007C8724;
static volatile int32_t*  const g_pModalActive       = (volatile int32_t*) 0x007C875C; // != 0 when Yes/No modal (Quit/Defaults) is open
static volatile int32_t*  const g_pControlsMenuRow   = (volatile int32_t*) 0x007C8A9C; // 0..3 native, 4 = CONTROLLER SETUP
static volatile int32_t*  const g_pMenuRowSelectable = (volatile int32_t*) 0x007C8F80;
static volatile uint32_t* const g_pMenuMouseActive   = (volatile uint32_t*)0x007C8F90;
static volatile uint32_t* const g_pMenuMouseMoved    = (volatile uint32_t*)0x007CF088;
static IDirect3DDevice8** const g_ppRwD3D8Device     = (IDirect3DDevice8**)0x00824448; // Live RenderWare D3D8 device (zero dummy HWND!)

// Verified Action IDs
enum ActionId : int {
    ACT_ACTION        = 0,   // USE (Triangle / Y)
    ACT_LOOK_BEHIND   = 1,   // LOOKB (R3)
    ACT_RELOAD        = 2,   // RELOAD (Square / X)
    ACT_SWITCH_WEAP   = 4,   // INVSWAP (Circle / B)
    ACT_QUICK_180     = 5,   // Native Quick 180 Turn
    ACT_LIGHT_ATTACK  = 6,   // ACTION1 (Cross / A, R2 / RT)
    ACT_STRONG_ATTACK = 8,   // ACTION2 (Square / X)
    ACT_MOVE_FORWARD  = 14,  // MFWD
    ACT_MOVE_BACK     = 15,  // MBACK
    ACT_STRAFE_LEFT   = 16,  // MLEFT
    ACT_STRAFE_RIGHT  = 17,  // MRIGHT
    ACT_PEEK_LEFT     = 18,  // PEEKL
    ACT_PEEK_RIGHT    = 19,  // PEEKR
    ACT_PAUSE         = 20,  // PAUSE (Start / Menu)
    ACT_TURN_LEFT     = 21,  // Tank turn left (Classic)
    ACT_TURN_RIGHT    = 22,  // Tank turn right (Classic)
    ACT_SPRINT        = 23,  // SPRINT
    ACT_SNEAK         = 24,  // SNEAK
    ACT_SPRINT_ALT    = 25,  // Secondary SPRINT query
    ACT_LOOK_BEHIND2  = 27,  // Secondary LOOKB / FreeLook query
    ACT_TARGET_LOCK   = 28,  // Lock On / Target
    ACT_FIRST_PERSON  = 31,  // PERSON1
    ACT_INV_UP        = 36,  // INVUP
    ACT_INV_DOWN      = 37   // INVDN
};

// PS2 CPad button bitmasks in 0x00725684 / 0x00725688
static constexpr uint32_t PS2_CROSS      = 0x00000001u;
static constexpr uint32_t PS2_SQUARE     = 0x00000002u;
static constexpr uint32_t PS2_TRIANGLE   = 0x00000010u;
static constexpr uint32_t PS2_CIRCLE     = 0x00000020u;
static constexpr uint32_t PS2_L1         = 0x00000040u;
static constexpr uint32_t PS2_L2         = 0x00000080u;
static constexpr uint32_t PS2_R1         = 0x00000100u;
static constexpr uint32_t PS2_R2         = 0x00000200u;
static constexpr uint32_t PS2_R3         = 0x00000400u;
static constexpr uint32_t PS2_START      = 0x00000800u;
static constexpr uint32_t PS2_DPAD_LEFT  = 0x00004000u;
static constexpr uint32_t PS2_DPAD_RIGHT = 0x00008000u;
static constexpr uint32_t PS2_QUICK180   = 0x10000000u;
static constexpr uint32_t PS2_SCENE_OK   = 0x00000004u; // Scene Failed / Mission Summary confirm bit (0x606ED0, 0x607550, 0x607670)
static constexpr uint32_t PS2_LSTICK     = 0x40000000u;
static constexpr uint32_t PS2_RSTICK     = 0x80000000u;
static constexpr uint32_t PAD_SYNTH_MASK = 0xD000CFF7u; // All bits synthesized by our XInput layer
static uint8_t** const    g_ppLocalPlayer= (uint8_t**)0x00715B9C;

enum class ActiveDevice { KeyboardMouse = 0, Controller = 1 };
enum class GlyphStyle   { Auto = 0, Xbox = 1, PlayStation = 2 };
enum class ControlPreset{ Modern = 0, Classic = 1 };
enum class SprintMode   { Hold = 0, Toggle = 1 };
enum class AimCurve     { Precision = 0, Linear = 1, Aggressive = 2 };

struct Config {
    GlyphStyle    glyphStyle      = GlyphStyle::Auto;
    ControlPreset preset          = ControlPreset::Modern;
    bool          invertLookY     = false;
    bool          invertLookX     = false;
    SprintMode    sprintMode      = SprintMode::Toggle;
    bool          vibration       = true;
    AimCurve      aimCurve        = AimCurve::Linear;
    float         lookSensitivity = 1.00f;
    float         stickDeadzone   = 0.18f;
    int           triggerThresh   = 35;
    int           menuRepeatDelay = 320;
    int           menuRepeatRate  = 110;
};

static Config       g_cfg;
static ActiveDevice g_activeDevice = ActiveDevice::KeyboardMouse;
static std::string  g_iniPath;
static std::string  g_txdPath;
static std::wstring g_assetsDirW;
static FILE*        g_log = nullptr;
static CRITICAL_SECTION g_cs;

// XInput dynamic binding
typedef DWORD (WINAPI *PFN_XInputGetState)(DWORD, XINPUT_STATE*);
typedef DWORD (WINAPI *PFN_XInputSetState)(DWORD, XINPUT_VIBRATION*);
static PFN_XInputGetState g_pXInputGetState = nullptr;
static PFN_XInputSetState g_pXInputSetState = nullptr;
static XINPUT_STATE g_xiCurr = {};
static XINPUT_STATE g_xiPrev = {};
static bool  g_xiConnected = false;
static DWORD g_xiUserIndex   = 0;

// Rumble & Scene Failed SendInput state
static float  g_rumbleImpL       = 0.0f;
static float  g_rumbleImpR       = 0.0f;
static DWORD  g_rumbleImpUntil   = 0;
static DWORD  g_lastMeleeSwingTick = 0;
static DWORD  g_lastExecPulseTick  = 0;
static bool   g_prevInExecution    = false;
static bool   g_prevAlerted        = false;
static float  g_prevPlayerHealth   = -1.0f;
static uint8_t* g_prevWeapPtr      = nullptr;
static int32_t  g_prevWeapAmmo     = -1;
static WORD   g_lastSentMotorL     = 0;
static WORD   g_lastSentMotorR     = 0;
static DWORD  g_synthKeyUntil      = 0;
static int    g_sfEnterFrames      = 0;
static int    g_sfEscFrames        = 0;
static WORD   g_pendingKeyUpVk     = 0;
static WORD   g_pendingKeyUpScan   = 0;
static DWORD  g_pendingKeyUpAt     = 0;

// State machines
static bool     g_isSprinting         = false;
static bool     g_prevSprintSprinting = false;
static bool     g_prevL3              = false;
static uint32_t g_synthPadButtonsCurr = 0;
static uint32_t g_synthPadButtonsPrev = 0;
static int      g_targetSwitchCurr    = 0;
static int      g_targetSwitchPrev    = 0;
static bool     g_blockFreeLookEntry  = false;
static bool     g_polledThisTick      = false;

// Controller settings UI state
static int   g_joyMenuRow     = 0;
static bool  g_joyOverlayOpen = false;
static bool  g_overlayDirty   = true;
static bool  g_prevF10        = false;
static bool  g_prevLClick     = false;
static POINT g_lastCursor     = { -1, -1 };

// Menu repeat tracking (0=Up, 1=Down, 2=Left, 3=Right, 4=KbUp, 5=KbDown, 6=KbLeft, 7=KbRight)
static DWORD g_lastNavTick[8] = {};
static bool  g_navHeld[8]     = {};

static void Log(const char* fmt, ...) {
    if (!g_log) return;
    EnterCriticalSection(&g_cs);
    va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap); fflush(g_log);
    LeaveCriticalSection(&g_cs);
}

static bool GameIsForeground() {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

// Reads Manhunt's own 10-slot DirectInput keyboard table at 0x00725698 (works under exclusive/foreground DI8!)
static bool AnyEngineKeyDown() {
    for (int i = 0; i < 10; ++i) {
        uint32_t kc = *(volatile uint32_t*)(ADDR_KeyboardSlots + i * 12);
        if (kc != 0xFFu && kc != 0u) return true;
    }
    return false;
}

static bool EngineKeyEdgeDown(uint32_t targetKeyCode) {
    for (int i = 0; i < 10; ++i) {
        uint32_t kc     = *(volatile uint32_t*)(ADDR_KeyboardSlots + i * 12);
        uint32_t isEdge = *(volatile uint32_t*)(ADDR_KeyboardSlots + i * 12 + 4);
        if (kc == targetKeyCode && isEdge != 0) return true;
    }
    return false;
}

static bool EngineKeyHeld(uint32_t targetKeyCode) {
    for (int i = 0; i < 10; ++i) {
        uint32_t kc = *(volatile uint32_t*)(ADDR_KeyboardSlots + i * 12);
        if (kc == targetKeyCode) return true;
    }
    return false;
}

static void LoadConfig() {
    auto rdInt = [&](const char* k, int def) -> int {
        return (int)GetPrivateProfileIntA("General", k, def, g_iniPath.c_str());
    };
    auto rdFlt = [&](const char* k, float def) {
        char buf[64] = {};
        GetPrivateProfileStringA("General", k, "", buf, sizeof(buf), g_iniPath.c_str());
        return buf[0] ? (float)atof(buf) : def;
    };
    g_cfg.glyphStyle      = (GlyphStyle)std::clamp(rdInt("GlyphStyle", 0), 0, 2);
    g_cfg.preset          = (ControlPreset)std::clamp(rdInt("ControlPreset", 0), 0, 1);
    g_cfg.invertLookY     = rdInt("InvertLookY", 0) != 0;
    g_cfg.invertLookX     = rdInt("InvertLookX", 0) != 0;
    g_cfg.sprintMode      = (SprintMode)std::clamp(rdInt("SprintMode", 1), 0, 1);
    g_cfg.vibration       = rdInt("Vibration", 1) != 0;
    g_cfg.aimCurve        = (AimCurve)std::clamp(rdInt("AimCurve", 1), 0, 2);
    g_cfg.lookSensitivity = std::clamp(rdFlt("LookSensitivity", 1.00f), 0.25f, 3.00f);
    g_cfg.stickDeadzone   = std::clamp(rdFlt("StickDeadzone", 0.18f), 0.05f, 0.45f);
    g_cfg.triggerThresh   = std::clamp(rdInt("TriggerThreshold", 35), 1, 254);
    g_cfg.menuRepeatDelay = std::clamp(rdInt("MenuRepeatDelay", 320), 100, 1500);
    g_cfg.menuRepeatRate  = std::clamp(rdInt("MenuRepeatRate", 110), 40, 800);
}

static void SaveConfig() {
    auto wrInt = [&](const char* k, int v) {
        char buf[32]; snprintf(buf, sizeof(buf), "%d", v);
        WritePrivateProfileStringA("General", k, buf, g_iniPath.c_str());
    };
    auto wrFlt = [&](const char* k, float v) {
        char buf[32]; snprintf(buf, sizeof(buf), "%.2f", v);
        WritePrivateProfileStringA("General", k, buf, g_iniPath.c_str());
    };
    wrInt("GlyphStyle",      (int)g_cfg.glyphStyle);
    wrInt("ControlPreset",   (int)g_cfg.preset);
    wrInt("InvertLookY",     g_cfg.invertLookY ? 1 : 0);
    wrInt("InvertLookX",     g_cfg.invertLookX ? 1 : 0);
    wrInt("SprintMode",      (int)g_cfg.sprintMode);
    wrInt("Vibration",       g_cfg.vibration ? 1 : 0);
    wrInt("AimCurve",        (int)g_cfg.aimCurve);
    wrFlt("LookSensitivity", g_cfg.lookSensitivity);
    wrFlt("StickDeadzone",   g_cfg.stickDeadzone);
    g_overlayDirty = true;
}

static void InitXInput() {
    const char* dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    for (auto* d : dlls) {
        HMODULE h = LoadLibraryA(d);
        if (h) {
            g_pXInputGetState = (PFN_XInputGetState)GetProcAddress(h, "XInputGetState");
            g_pXInputSetState = (PFN_XInputSetState)GetProcAddress(h, "XInputSetState");
            if (g_pXInputGetState) { Log("[Pad] Loaded %s\n", d); return; }
        }
    }
    Log("[Pad] Warning: no XInput DLL available\n");
}

static float NormAxis(SHORT v, float dz) {
    float f = (v < 0) ? (float)v / 32768.0f : (float)v / 32767.0f;
    float a = fabsf(f);
    if (a <= dz) return 0.0f;
    float scaled = (a - dz) / (1.0f - dz);
    return (f < 0) ? -scaled : scaled;
}

static bool BtnDown(const XINPUT_STATE& s, WORD mask) {
    return (s.Gamepad.wButtons & mask) != 0;
}

static bool s_trigCurr[2] = { false, false };
static bool s_trigPrev[2] = { false, false };

static void UpdateTriggerHysteresis() {
    s_trigPrev[0] = s_trigCurr[0];
    s_trigPrev[1] = s_trigCurr[1];
    int onThresh  = std::max(g_cfg.triggerThresh, 45);
    int offThresh = std::max(10, onThresh - 20);
    BYTE vl = g_xiCurr.Gamepad.bLeftTrigger;
    BYTE vr = g_xiCurr.Gamepad.bRightTrigger;
    s_trigCurr[0] = s_trigCurr[0] ? (vl >= (BYTE)offThresh) : (vl >= (BYTE)onThresh);
    s_trigCurr[1] = s_trigCurr[1] ? (vr >= (BYTE)offThresh) : (vr >= (BYTE)onThresh);
}

static bool TrigDown(const XINPUT_STATE& s, bool right) {
    int idx = right ? 1 : 0;
    if (&s == &g_xiCurr) return s_trigCurr[idx];
    if (&s == &g_xiPrev) return s_trigPrev[idx];
    BYTE v = right ? s.Gamepad.bRightTrigger : s.Gamepad.bLeftTrigger;
    return v >= (BYTE)std::max(g_cfg.triggerThresh, 45);
}

static GlyphStyle EffectiveGlyphStyle() {
    if (g_cfg.glyphStyle != GlyphStyle::Auto) return g_cfg.glyphStyle;
    return GlyphStyle::Xbox;
}

// ============================================================================
// Trampoline, CALL Hook & Single-Byte Patch Helpers
// ============================================================================
static void* InstallHook(uintptr_t addr, void* hookFn, const uint8_t* expected, size_t steal, int relOff, const char* name) {
    uint8_t* target = (uint8_t*)addr;
    MEMORY_BASIC_INFORMATION mbi = {};
    if (!VirtualQuery(target, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return nullptr;
    if (expected && memcmp(target, expected, steal) != 0) {
        Log("[Pad] Skip %s: signature mismatch at 0x%08X\n", name, (unsigned)addr);
        return nullptr;
    }
    uint8_t* tramp = (uint8_t*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return nullptr;
    memcpy(tramp, target, steal);
    if (relOff >= 0 && (size_t)relOff + 5 <= steal) {
        int32_t rel = *(int32_t*)(target + relOff + 1);
        uintptr_t dest = (addr + relOff + 5) + rel;
        *(int32_t*)(tramp + relOff + 1) = (int32_t)(dest - ((uintptr_t)tramp + relOff + 5));
    }
    tramp[steal] = 0xE9;
    *(int32_t*)(tramp + steal + 1) = (int32_t)((addr + steal) - ((uintptr_t)tramp + steal + 5));

    DWORD oldProt = 0;
    if (!VirtualProtect(target, steal, PAGE_EXECUTE_READWRITE, &oldProt)) return nullptr;
    target[0] = 0xE9;
    *(int32_t*)(target + 1) = (int32_t)((uintptr_t)hookFn - (addr + 5));
    for (size_t i = 5; i < steal; i++) target[i] = 0x90;
    VirtualProtect(target, steal, oldProt, &oldProt);
    Log("[Pad] Hooked %s at 0x%08X (steal=%zu)\n", name, (unsigned)addr, steal);
    return tramp;
}

static void* InstallCallHook(uintptr_t addr, void* hookFn, const uint8_t* expected5, const char* name) {
    uint8_t* target = (uint8_t*)addr;
    MEMORY_BASIC_INFORMATION mbi = {};
    if (!VirtualQuery(target, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || target[0] != 0xE8) return nullptr;
    if (expected5 && memcmp(target, expected5, 5) != 0) {
        Log("[Pad] Skip CallHook %s: signature mismatch at 0x%08X\n", name, (unsigned)addr);
        return nullptr;
    }
    int32_t origRel = *(int32_t*)(target + 1);
    uintptr_t origDest = (addr + 5) + origRel;
    DWORD oldProt = 0;
    if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProt)) return nullptr;
    *(int32_t*)(target + 1) = (int32_t)((uintptr_t)hookFn - (addr + 5));
    VirtualProtect(target, 5, oldProt, &oldProt);
    Log("[Pad] CallHooked %s at 0x%08X -> orig 0x%08X\n", name, (unsigned)addr, (unsigned)origDest);
    return (void*)origDest;
}

static bool PatchByteVerified(uintptr_t addr, uint8_t expected, uint8_t replacement, const char* name) {
    uint8_t* p = (uint8_t*)addr;
    MEMORY_BASIC_INFORMATION mbi = {};
    if (!VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || *p != expected) {
        Log("[Pad] Skip byte patch %s at 0x%08X\n", name, (unsigned)addr);
        return false;
    }
    DWORD oldProt = 0;
    if (!VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &oldProt)) return false;
    *p = replacement;
    VirtualProtect(p, 1, oldProt, &oldProt);
    Log("[Pad] Patched %s at 0x%08X (0x%02X -> 0x%02X)\n", name, (unsigned)addr, expected, replacement);
    return true;
}

// ============================================================================
// Function Pointer Typedefs & Originals
// ============================================================================
typedef int  (__cdecl *PFN_IntVoid)();
typedef int  (__cdecl *PFN_GetActionState)(int, int);
typedef void (__cdecl *PFN_Void)();
typedef void (__fastcall *PFN_ThisCallVoid)(void*);
typedef void (__cdecl *PFN_PrintString)(const wchar_t*, float, float, float, float, int, float);
typedef int  (__cdecl *PFN_RowBox)(const wchar_t*, float, float, float, float, int);
typedef void (__cdecl *PFN_MenuText)(const wchar_t*, float, float, float, float);

static PFN_IntVoid        g_origIsPadConnected     = nullptr;
static PFN_GetActionState g_origGetActionState     = nullptr;
static PFN_Void           g_origGameFrame          = nullptr;
static PFN_ThisCallVoid   g_origEnterFreeLook      = nullptr;
static PFN_Void           g_origMenuDraw           = nullptr;
static PFN_RowBox         g_origRowBox             = nullptr;
static PFN_MenuText       g_origMenuText           = nullptr;
static PFN_IntVoid        g_origControlsMenuUpdate = nullptr;
static PFN_IntVoid        g_origControlsMenuDraw   = nullptr;
static PFN_IntVoid        g_origMenuUp             = nullptr;
static PFN_IntVoid        g_origMenuDown           = nullptr;
static PFN_IntVoid        g_origMenuLeft           = nullptr;
static PFN_IntVoid        g_origMenuRight          = nullptr;
static PFN_IntVoid        g_origMenuConfirm        = nullptr;
static PFN_IntVoid        g_origMenuBack           = nullptr;
static PFN_PrintString    g_origPrintString        = nullptr;

// ============================================================================
// Action Mapping & Strictly Frame-Synchronized XInput Polling
// ============================================================================
static bool EvalActionOnState(int actionId, const XINPUT_STATE& st, bool sprintingState) {
    if (!g_xiConnected) return false;
    float lx = NormAxis(st.Gamepad.sThumbLX, g_cfg.stickDeadzone);
    float ly = NormAxis(st.Gamepad.sThumbLY, g_cfg.stickDeadzone);
    bool l1 = BtnDown(st, XINPUT_GAMEPAD_LEFT_SHOULDER);
    bool r1 = BtnDown(st, XINPUT_GAMEPAD_RIGHT_SHOULDER);
    bool l2 = TrigDown(st, false);
    bool r2 = TrigDown(st, true);
    bool a  = BtnDown(st, XINPUT_GAMEPAD_A);
    bool x  = BtnDown(st, XINPUT_GAMEPAD_X);
    bool y  = BtnDown(st, XINPUT_GAMEPAD_Y);
    bool b  = BtnDown(st, XINPUT_GAMEPAD_B);
    bool l3 = BtnDown(st, XINPUT_GAMEPAD_LEFT_THUMB);
    bool r3 = BtnDown(st, XINPUT_GAMEPAD_RIGHT_THUMB);
    bool dL = BtnDown(st, XINPUT_GAMEPAD_DPAD_LEFT);
    bool dR = BtnDown(st, XINPUT_GAMEPAD_DPAD_RIGHT);
    bool dD = BtnDown(st, XINPUT_GAMEPAD_DPAD_DOWN);
    bool stBtn = BtnDown(st, XINPUT_GAMEPAD_START);

    // When holding Peek in Classic, suppress Left Stick drift up to 0.70 so Cash stays in Idle and DoPeek doesn't abort
    bool peekReq = (g_cfg.preset == ControlPreset::Modern) ? (l1 || r1 || dL || dR) : (dL || dR);
    if (peekReq && sqrtf(lx * lx + ly * ly) < 0.70f) {
        lx = 0.0f;
        ly = 0.0f;
    }

    float lMag = sqrtf(lx * lx + ly * ly);
    if (g_cfg.preset == ControlPreset::Modern) {
        switch (actionId) {
            case ACT_MOVE_FORWARD:  return ly >  0.15f;
            case ACT_MOVE_BACK:     return ly < -0.15f;
            case ACT_STRAFE_LEFT:   return lx < -0.15f;
            case ACT_STRAFE_RIGHT:  return lx >  0.15f;
            case ACT_TURN_LEFT:     return false;
            case ACT_TURN_RIGHT:    return false;
            case ACT_SNEAK:         return (lMag > 0.0f && lMag <= 0.80f); // 0..80% tilt sneaks, top 20% walks!
            case ACT_SPRINT:
            case ACT_SPRINT_ALT:    return (g_cfg.sprintMode == SprintMode::Toggle) ? sprintingState : l3;
            case ACT_PEEK_LEFT:     return l1 || dL;
            case ACT_PEEK_RIGHT:    return r1 || dR;
            case ACT_TARGET_LOCK:   return l2;
            case ACT_LIGHT_ATTACK:  return r2 || a;
            case ACT_STRONG_ATTACK: return x;
            case ACT_RELOAD:        return x;
            case ACT_ACTION:        return y;
            case ACT_SWITCH_WEAP:   return b;
            case ACT_LOOK_BEHIND:   return r3;    // Look Behind ONLY (never actionId 27 which is RMB secondary attack!)
            case ACT_LOOK_BEHIND2:  return false;
            case ACT_QUICK_180:     return dD;    // Single-frame edge via isHeld == 0; L2+R2 unassigned!
            case ACT_PAUSE:         return stBtn;
            default:                return false;
        }
    } else {
        // Preset B: Classic (PS2 DualShock 2)
        switch (actionId) {
            case ACT_MOVE_FORWARD:  return ly >  0.15f;
            case ACT_MOVE_BACK:     return ly < -0.15f;
            case ACT_TURN_LEFT:     return false; // Classic turn handled via SendLook mouse-X (21/22 are sniper zoom!)
            case ACT_TURN_RIGHT:    return false;
            case ACT_STRAFE_LEFT:   return l2 && !r2;
            case ACT_STRAFE_RIGHT:  return r2 && !l2;
            case ACT_SNEAK:         return (lMag > 0.0f && lMag <= 0.80f); // 0..80% tilt sneaks, top 20% walks!
            case ACT_SPRINT:
            case ACT_SPRINT_ALT:    return r1;
            case ACT_TARGET_LOCK:   return l1;
            case ACT_LIGHT_ATTACK:  return a;
            case ACT_STRONG_ATTACK: return x;
            case ACT_RELOAD:        return x;
            case ACT_ACTION:        return y;
            case ACT_SWITCH_WEAP:   return b;
            case ACT_PEEK_LEFT:     return dL;
            case ACT_PEEK_RIGHT:    return dR;
            case ACT_LOOK_BEHIND:   return r3 && !l1;
            case ACT_LOOK_BEHIND2:  return false;
            case ACT_FIRST_PERSON: {
                // Classic (PS2) Right Stick: enter First-Person Free Look when pushed (and exit on release) while L1 not held
                float rxx = NormAxis(st.Gamepad.sThumbRX, g_cfg.stickDeadzone);
                float ryy = NormAxis(st.Gamepad.sThumbRY, g_cfg.stickDeadzone);
                bool rStickLook = !l1 && (sqrtf(rxx * rxx + ryy * ryy) > 0.25f);
                return (l1 && r3) || rStickLook;
            }
            case ACT_QUICK_180:     return l2 && r2;
            case ACT_PAUSE:         return stBtn;
            default:                return false;
        }
    }
}

// ---- Edge latching: guarantees a single-frame button-down is never lost between polls and game reads ----
static bool   g_actLatched[48]   = {};
static bool   g_actObserved[48]  = {};
static WORD   g_menuEdges        = 0;       // XInput rising edges accumulated until the next menu draw consumes them
static DWORD  g_synthMouseUntil  = 0;       // ignore engine mouse deltas caused by our own SendInput
static DWORD  g_lastStickTick    = 0;
static float  g_mouseAccumX = 0.0f, g_mouseAccumY = 0.0f;

static void SendLook(float dx, float dy) {
    g_mouseAccumX += dx; g_mouseAccumY += dy;
    LONG ix = (LONG)g_mouseAccumX, iy = (LONG)g_mouseAccumY;
    if (ix == 0 && iy == 0) return;
    g_mouseAccumX -= (float)ix; g_mouseAccumY -= (float)iy;
    if (!GameIsForeground()) return;
    INPUT inp = {};
    inp.type = INPUT_MOUSE;
    inp.mi.dx = ix; inp.mi.dy = iy;
    inp.mi.dwFlags = MOUSEEVENTF_MOVE;
    g_synthMouseUntil = GetTickCount() + 120;
    SendInput(1, &inp, sizeof(INPUT));
}

// Called STRICTLY ONCE per 60Hz game/menu frame at 0x004BDD20 right before 0x004D7EB0 runs!
static DWORD  g_sceneFailedUntil = 0;       // Set by Hook_PrintString while "Scene Failed!" is on screen
static DWORD  g_lastPostInputTick = 0;
static DWORD  g_lastMenuDrawTick  = 0;

static void PollXInputOncePerFrame() {
    g_xiPrev = g_xiCurr;
    g_prevSprintSprinting = g_isSprinting;
    g_targetSwitchPrev = g_targetSwitchCurr;

    ZeroMemory(&g_xiCurr, sizeof(g_xiCurr));
    g_xiConnected = false;
    if (g_pXInputGetState) {
        for (DWORD i = 0; i < 4; i++) {
            if (g_pXInputGetState(i, &g_xiCurr) == ERROR_SUCCESS) {
                g_xiConnected = true;
                g_xiUserIndex = i;
                break;
            }
        }
    }
    if (!g_xiConnected) { memset(g_actLatched, 0, sizeof(g_actLatched)); g_menuEdges = 0; s_trigCurr[0] = s_trigCurr[1] = false; return; }
    UpdateTriggerHysteresis();

    float lx = NormAxis(g_xiCurr.Gamepad.sThumbLX, g_cfg.stickDeadzone);
    float ly = NormAxis(g_xiCurr.Gamepad.sThumbLY, g_cfg.stickDeadzone);
    float rx = NormAxis(g_xiCurr.Gamepad.sThumbRX, g_cfg.stickDeadzone);
    float ry = NormAxis(g_xiCurr.Gamepad.sThumbRY, g_cfg.stickDeadzone);
    bool anyPad = (g_xiCurr.Gamepad.wButtons != 0) ||
                  TrigDown(g_xiCurr, false) || TrigDown(g_xiCurr, true) ||
                  fabsf(lx) > 0.0f || fabsf(ly) > 0.0f || fabsf(rx) > 0.0f || fabsf(ry) > 0.0f;
    if (anyPad) {
        g_activeDevice = ActiveDevice::Controller;
    }

    bool inMenu = (*g_pCurrentMenuId != -1);
    bool aiming = (g_cfg.preset == ControlPreset::Modern)
        ? TrigDown(g_xiCurr, false)
        : BtnDown(g_xiCurr, XINPUT_GAMEPAD_LEFT_SHOULDER);

    // Target switch on Right Stick X while holding Lock-On
    g_targetSwitchCurr = 0;
    if (!inMenu && aiming) {
        if (rx < -0.60f) g_targetSwitchCurr = -1;
        else if (rx > 0.60f) g_targetSwitchCurr = 1;
    }

    // Modern Sprint Toggle state machine (resets on deadzone, menu, aim, sneak)
    bool l3 = BtnDown(g_xiCurr, XINPUT_GAMEPAD_LEFT_THUMB);
    float lMag = sqrtf(lx * lx + ly * ly);
    if (g_cfg.preset == ControlPreset::Modern && g_cfg.sprintMode == SprintMode::Toggle) {
        if (l3 && !g_prevL3 && lMag > 0.0f && !inMenu && !aiming) {
            g_isSprinting = !g_isSprinting;
        }
        if (lMag <= 0.05f || inMenu || aiming) {
            g_isSprinting = false;
        }
    } else {
        g_isSprinting = false;
    }
    g_prevL3 = l3;

    // Menu edge latch (never discard when CurrentMenuId == -1, e.g. Scene Failed screen!)
    g_menuEdges |= (WORD)(g_xiCurr.Gamepad.wButtons & ~g_xiPrev.Gamepad.wButtons);
    for (int id = 0; id < 40; ++id) {
        if (inMenu) { g_actLatched[id] = false; continue; }
        bool c = EvalActionOnState(id, g_xiCurr, g_isSprinting);
        bool p = EvalActionOnState(id, g_xiPrev, g_prevSprintSprinting);
        // For ACT_FIRST_PERSON (31) in Classic, toggle on BOTH press and release of Right Stick
        if (id == ACT_FIRST_PERSON && g_cfg.preset == ControlPreset::Classic && c != p) {
            g_actLatched[id] = true;
        } else if (c && !p) {
            g_actLatched[id] = true;
        } else {
            // Never hold an unconsumed rising edge across multiple frames (prevents delayed 2nd shot after shotgun pump)
            g_actLatched[id] = false;
        }
    }
}

static void InjectPadFrame(bool doLook);
static void InjectMenuKeyCode(uint32_t kc);
static void HookD3D8DeviceIfReady();

static void SetMotors(float left01, float right01) {
    if (!g_pXInputSetState || !g_xiConnected) return;
    WORD ml = (WORD)(std::clamp(left01,  0.0f, 1.0f) * 65535.0f);
    WORD mr = (WORD)(std::clamp(right01, 0.0f, 1.0f) * 65535.0f);
    if (ml == g_lastSentMotorL && mr == g_lastSentMotorR) return;
    XINPUT_VIBRATION vib = { ml, mr };
    DWORD rc = g_pXInputSetState(g_xiUserIndex, &vib);
    static bool s_loggedVib = false;
    if (!s_loggedVib && (ml > 0 || mr > 0)) {
        s_loggedVib = true;
        Log("[Vib] XInputSetState(idx=%u, L=%u, R=%u) -> %u\n", g_xiUserIndex, ml, mr, rc);
    }
    g_lastSentMotorL = ml;
    g_lastSentMotorR = mr;
}

static void TriggerRumble(float left01, float right01, DWORD durationMs) {
    if (!g_cfg.vibration || !g_xiConnected) return;
    DWORD until = GetTickCount() + durationMs;
    if ((int32_t)(g_rumbleImpUntil - GetTickCount()) > 0) {
        g_rumbleImpL = std::max(g_rumbleImpL, left01);
        g_rumbleImpR = std::max(g_rumbleImpR, right01);
        if ((int32_t)(until - g_rumbleImpUntil) > 0) g_rumbleImpUntil = until;
    } else {
        g_rumbleImpL = left01;
        g_rumbleImpR = right01;
        g_rumbleImpUntil = until;
    }
}

static void UpdateRumble() {
    if (!g_cfg.vibration || !g_xiConnected || *g_pCurrentMenuId != -1 || *g_pInputEnabled == 0) {
        g_rumbleImpUntil = 0;
        g_prevPlayerHealth = -1.0f;
        g_prevWeapPtr = nullptr;
        g_prevWeapAmmo = -1;
        g_prevInExecution = false;
        g_prevAlerted = false;
        SetMotors(0.0f, 0.0f);
        return;
    }
    DWORD now = GetTickCount();
    uint8_t* player = *g_ppLocalPlayer;
    float health = 0.0f;
    bool alive = false;
    if (player) {
        health = *(volatile float*)(player + 0x14);
        alive = (health > 0.0f && health <= 200.0f);

        // 1. Taking damage
        if (g_prevPlayerHealth > 0.0f && health < g_prevPlayerHealth - 0.5f && health >= 0.0f) {
            float dmg = g_prevPlayerHealth - health;
            float s = std::clamp(0.45f + dmg / 60.0f, 0.45f, 1.0f);
            TriggerRumble(s, s * 0.55f, 210);
        }
        g_prevPlayerHealth = health;

        // 2. Firing a gun (ammo drop on equipped CWeapon* = *(item + 0x1ac))
        int32_t slotIdx = *(volatile int32_t*)(player + 0x154);
        uint8_t* weap = nullptr;
        if (slotIdx >= 0 && slotIdx < 16) {
            uint8_t* inv = *(uint8_t* volatile*)(player + 0x150);
            if (inv) {
                uint8_t** items = *(uint8_t** volatile*)(inv + 0x8);
                if (items && items[slotIdx]) weap = *(uint8_t* volatile*)(items[slotIdx] + 0x1AC);
            }
        }
        if (weap) {
            int32_t ammo = *(volatile int32_t*)(weap + 0xA0);
            if (weap == g_prevWeapPtr && g_prevWeapAmmo > 0 && ammo >= 0 && ammo < g_prevWeapAmmo && (g_prevWeapAmmo - ammo) <= 4) {
                TriggerRumble(0.75f, 0.90f, 115);
            }
            g_prevWeapPtr = weap;
            g_prevWeapAmmo = ammo;
        } else {
            g_prevWeapPtr = nullptr;
            g_prevWeapAmmo = -1;
        }

        // 3. Executions (player + 0x478 == 3)
        bool inExec = (*(volatile int32_t*)(player + 0x478) == 3);
        if (inExec && !g_prevInExecution) {
            TriggerRumble(0.70f, 0.50f, 170);
            g_lastExecPulseTick = now;
        } else if (inExec && (now - g_lastExecPulseTick) >= 420) {
            TriggerRumble(0.55f, 0.45f, 120);
            g_lastExecPulseTick = now;
        } else if (!inExec && g_prevInExecution) {
            TriggerRumble(0.80f, 0.65f, 180);
        }
        g_prevInExecution = inExec;

        // Track melee swing window ONLY on actual attack input (never on L2/LT target lock)
        static bool s_prevAtk = false;
        bool atkNow = EvalActionOnState(ACT_LIGHT_ATTACK, g_xiCurr, g_isSprinting) ||
                      EvalActionOnState(ACT_STRONG_ATTACK, g_xiCurr, g_isSprinting) ||
                      (*g_pMouseButtons & 1u) != 0;
        if (atkNow && !s_prevAtk && !inExec) {
            g_lastMeleeSwingTick = now;
        }
        s_prevAtk = atkNow;
    } else {
        g_prevPlayerHealth = -1.0f;
        g_prevWeapPtr = nullptr;
        g_prevWeapAmmo = -1;
        g_prevInExecution = false;
        g_prevAlerted = false;
    }

    // 4. Alerted / Spotted (0x007CF304 / 0x00799F74): one strong rumble on initial alert
    bool isAlerted = alive && ((*(volatile int32_t*)0x007CF304 != 0) || (*(volatile int32_t*)0x00799F74 != 0));
    if (isAlerted && !g_prevAlerted) {
        TriggerRumble(0.85f, 0.70f, 220);
    }
    g_prevAlerted = isAlerted;

    float outL = 0.0f, outR = 0.0f;
    if ((int32_t)(g_rumbleImpUntil - now) > 0) {
        outL = g_rumbleImpL;
        outR = g_rumbleImpR;
    }

    // 5. Subtle sprint footstep taps (only while alive, sprinting, and actively moving)
    if (alive && !g_prevInExecution && EvalActionOnState(ACT_SPRINT, g_xiCurr, g_isSprinting)) {
        float lx = NormAxis(g_xiCurr.Gamepad.sThumbLX, g_cfg.stickDeadzone);
        float ly = NormAxis(g_xiCurr.Gamepad.sThumbLY, g_cfg.stickDeadzone);
        if ((lx * lx + ly * ly) > 0.04f && (now % 270) < 55) {
            outL = std::max(outL, 0.13f);
            outR = std::max(outR, 0.07f);
        }
    }

    SetMotors(outL, outR);
}

static void TriggerSceneFailedKey(WORD vk, WORD scan) {
    if (g_pendingKeyUpVk != 0) {
        INPUT up = {};
        up.type = INPUT_KEYBOARD;
        up.ki.wVk = 0;
        up.ki.wScan = g_pendingKeyUpScan;
        up.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        SendInput(1, &up, sizeof(INPUT));
    }
    INPUT dn = {};
    dn.type = INPUT_KEYBOARD;
    dn.ki.wVk = 0;
    dn.ki.wScan = scan;
    dn.ki.dwFlags = KEYEVENTF_SCANCODE;
    SendInput(1, &dn, sizeof(INPUT));
    g_pendingKeyUpVk = vk;
    g_pendingKeyUpScan = scan;
    g_pendingKeyUpAt = GetTickCount() + 65;
    g_synthKeyUntil = GetTickCount() + 180;
}

static void PumpSynthKeyUp() {
    if (g_pendingKeyUpVk != 0 && (int32_t)(GetTickCount() - g_pendingKeyUpAt) >= 0) {
        INPUT up = {};
        up.type = INPUT_KEYBOARD;
        up.ki.wVk = 0;
        up.ki.wScan = g_pendingKeyUpScan;
        up.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        SendInput(1, &up, sizeof(INPUT));
        g_pendingKeyUpVk = 0;
        g_pendingKeyUpScan = 0;
    }
}

typedef int (__thiscall *PFN_MeleeHitPed)(void*, void*, float);
typedef int (__cdecl *PFN_MeleeHitWall)(void*, void*, void*, void*);
static PFN_MeleeHitPed  g_origMeleeHitPed  = nullptr;
static PFN_MeleeHitWall g_origMeleeHitWall = nullptr;

static int __fastcall Hook_MeleeHitPed(void* shotThis, void*, void* pos, float dmg) {
    if (shotThis) {
        uint8_t* weap = *(uint8_t**)((uint8_t*)shotThis + 8);
        if (weap) {
            uint8_t* owner = *(uint8_t**)(weap + 8);
            if (owner && owner == *g_ppLocalPlayer) {
                TriggerRumble(0.65f, 0.55f, 130);
            }
        }
    }
    return g_origMeleeHitPed ? g_origMeleeHitPed(shotThis, pos, dmg) : 0;
}

static int __cdecl Hook_MeleeHitWall(void* a1, void* a2, void* a3, void* a4) {
    if ((GetTickCount() - g_lastMeleeSwingTick) < 450) {
        TriggerRumble(0.32f, 0.38f, 80);
    }
    return g_origMeleeHitWall ? g_origMeleeHitWall(a1, a2, a3, a4) : 0;
}

// CALL-hook on 0x004BDD20 (call 0x004D7EB0) — runs strictly ONCE per real 60Hz frame AFTER Keyboard/Mouse are read and BEFORE game/menu logic!
static void __cdecl Hook_GameFrame() {
    HookD3D8DeviceIfReady();
    PumpSynthKeyUp();

    // 1. Detect Keyboard / Mouse activity directly from Manhunt's live DirectInput buffers
    bool kbOrMouseNow = (((int32_t)(g_synthKeyUntil - GetTickCount()) <= 0) && AnyEngineKeyDown()) ||
                        (*g_pMouseButtons != 0) ||
                        ((int32_t)(g_synthMouseUntil - GetTickCount()) <= 0 &&
                         (fabsf(*g_pMouseDeltaX) > 0.001f || fabsf(*g_pMouseDeltaY) > 0.001f));
    if (kbOrMouseNow) {
        g_activeDevice = ActiveDevice::KeyboardMouse;
    }

    // 2. Poll XInput strictly once for this frame (preserving exact 1-frame edges for menus & gameplay!)
    PollXInputOncePerFrame();

    g_polledThisTick = true;
    InjectPadFrame(false); // buttons/axes must be present BEFORE the game tick reads them
    {
        int32_t curMenu = *g_pCurrentMenuId;
        bool sceneFailedActive = ((int32_t)(g_sceneFailedUntil - GetTickCount()) > 0) || (*(volatile int32_t*)0x007C9974 == 1);
        bool allowMenuInject = g_xiConnected && (curMenu != -1 || *g_pInputEnabled == 0 || sceneFailedActive) &&
                               !g_joyOverlayOpen && !(curMenu == 18 && *g_pControlsMenuRow == 4);
        if (allowMenuInject) {
            if (sceneFailedActive) {
                if (g_menuEdges & XINPUT_GAMEPAD_A) g_sfEnterFrames = 3;
                if (g_menuEdges & XINPUT_GAMEPAD_B) g_sfEscFrames   = 3;
            } else {
                g_sfEnterFrames = 0;
                g_sfEscFrames   = 0;
            }
            if ((g_menuEdges & XINPUT_GAMEPAD_A) || g_sfEnterFrames > 0) InjectMenuKeyCode(0x415u);
            if ((g_menuEdges & XINPUT_GAMEPAD_B) || g_sfEscFrames > 0)   InjectMenuKeyCode(0x3E8u);
            if (sceneFailedActive) {
                if (BtnDown(g_xiCurr, XINPUT_GAMEPAD_A)) *g_pPadButtonsCurr |= PS2_SCENE_OK;
                if (BtnDown(g_xiCurr, XINPUT_GAMEPAD_B)) *g_pPadButtonsCurr |= PS2_SQUARE;
            } else {
                if (g_menuEdges & XINPUT_GAMEPAD_A) *g_pPadButtonsCurr |= PS2_SCENE_OK;
                if (g_menuEdges & XINPUT_GAMEPAD_B) *g_pPadButtonsCurr |= PS2_SQUARE;
            }
        } else {
            g_sfEnterFrames = 0;
            g_sfEscFrames   = 0;
        }
        if (g_sfEnterFrames > 0) g_sfEnterFrames--;
        if (g_sfEscFrames   > 0) g_sfEscFrames--;
        if (g_xiConnected && sceneFailedActive) {
            if (g_menuEdges & XINPUT_GAMEPAD_A) TriggerSceneFailedKey(VK_RETURN, 0x1C);
            if (g_menuEdges & XINPUT_GAMEPAD_B) TriggerSceneFailedKey(VK_ESCAPE, 0x01);
        }
    }
    UpdateRumble();
    if (g_origGameFrame) g_origGameFrame();
}

static float ApplyAimCurve(float v) {
    float a = fabsf(v);
    if (a <= 0.0f) return 0.0f;
    float curved = a;
    if (g_cfg.aimCurve == AimCurve::Precision)       curved = powf(a, 2.10f);
    else if (g_cfg.aimCurve == AimCurve::Aggressive) curved = powf(a, 0.65f);
    return (v < 0.0f) ? -curved : curved;
}

// Runs AFTER the engine's own keyboard/mouse translator (0x004BDD40) so nothing can overwrite our axes / mouse deltas.
static void InjectPadFrame(bool doLook) {
    if (g_xiConnected && *g_pInputEnabled != 0 && *g_pCurrentMenuId == -1) {
        float lx = NormAxis(g_xiCurr.Gamepad.sThumbLX, g_cfg.stickDeadzone);
        float ly = NormAxis(g_xiCurr.Gamepad.sThumbLY, g_cfg.stickDeadzone);
        float rx = NormAxis(g_xiCurr.Gamepad.sThumbRX, g_cfg.stickDeadzone);
        float ry = NormAxis(g_xiCurr.Gamepad.sThumbRY, g_cfg.stickDeadzone);

        bool peekHeld = EvalActionOnState(ACT_PEEK_LEFT, g_xiCurr, g_isSprinting) ||
                        EvalActionOnState(ACT_PEEK_RIGHT, g_xiCurr, g_isSprinting);
        if (peekHeld && sqrtf(lx * lx + ly * ly) < 0.70f) {
            lx = 0.0f;
            ly = 0.0f;
        }

        uint32_t btns = 0;
        if (BtnDown(g_xiCurr, XINPUT_GAMEPAD_A)) btns |= PS2_SCENE_OK;
        if (EvalActionOnState(ACT_LIGHT_ATTACK,  g_xiCurr, g_isSprinting)) btns |= PS2_CROSS;
        if (EvalActionOnState(ACT_STRONG_ATTACK, g_xiCurr, g_isSprinting)) btns |= PS2_SQUARE;
        if (EvalActionOnState(ACT_RELOAD,        g_xiCurr, g_isSprinting)) btns |= PS2_SQUARE;
        if (EvalActionOnState(ACT_ACTION,        g_xiCurr, g_isSprinting)) btns |= PS2_TRIANGLE;
        if (EvalActionOnState(ACT_SWITCH_WEAP,   g_xiCurr, g_isSprinting)) btns |= PS2_CIRCLE;
        if (EvalActionOnState(ACT_TARGET_LOCK,   g_xiCurr, g_isSprinting)) btns |= PS2_L1;
        if (EvalActionOnState(ACT_STRAFE_LEFT,   g_xiCurr, g_isSprinting)) btns |= PS2_L2;
        if (EvalActionOnState(ACT_SPRINT,        g_xiCurr, g_isSprinting)) btns |= PS2_R1;
        if (EvalActionOnState(ACT_STRAFE_RIGHT,  g_xiCurr, g_isSprinting)) btns |= PS2_R2;
        if (EvalActionOnState(ACT_LOOK_BEHIND,   g_xiCurr, g_isSprinting)) btns |= PS2_R3;
        if (EvalActionOnState(ACT_PAUSE,         g_xiCurr, g_isSprinting)) btns |= PS2_START;
        if (EvalActionOnState(ACT_PEEK_LEFT,     g_xiCurr, g_isSprinting)) btns |= PS2_DPAD_LEFT;
        if (EvalActionOnState(ACT_PEEK_RIGHT,    g_xiCurr, g_isSprinting)) btns |= PS2_DPAD_RIGHT;
        if (EvalActionOnState(ACT_QUICK_180,     g_xiCurr, g_isSprinting)) btns |= PS2_QUICK180;

        static DWORD s_lastLookTick = 0;
        DWORD nowTick = GetTickCount();
        float dtScale = (s_lastLookTick == 0) ? 1.0f : std::clamp((float)(nowTick - s_lastLookTick) / 16.67f, 0.0f, 2.5f);
        s_lastLookTick = nowTick;

        // NOTE: 0x004921D8 only resets 0x725674..0x725688 when a keyboard/mouse event fires!
        // We MUST explicitly clear our own previous synthetic bits & stick axes when released,
        // otherwise PS2_LSTICK and *g_pPadLeftY stay stuck non-zero in RAM and abort DoPeek (0x4A146E)!
        uint32_t stickBits = 0;
        if (g_cfg.preset == ControlPreset::Modern) {
            if (fabsf(rx) > 0.0f || fabsf(ry) > 0.0f) g_lastStickTick = nowTick;
            g_blockFreeLookEntry = (int32_t)(nowTick - g_lastStickTick) < 1500 && g_lastStickTick != 0;
            // Modern Left Stick maps via GetActionState (WASD + Sneak at <=50% tilt) without setting PS2_LSTICK!
            // That keeps [player+0x87C]=1 (weapon crosshair always visible) and [player+0x498/49C]=0 (Peek never blocked).
            *g_pPadLeftX = 0.0f;
            *g_pPadLeftY = 0.0f;
            *g_pPadRightX = 0.0f;
            *g_pPadRightY = 0.0f;
            if (doLook && (fabsf(rx) > 0.0f || fabsf(ry) > 0.0f)) {
                float crx = ApplyAimCurve(rx);
                float cry = ApplyAimCurve(ry);
                float dx = crx * 14.0f * g_cfg.lookSensitivity * dtScale * (g_cfg.invertLookX ? -1.0f :  1.0f);
                float dy = cry * 11.0f * g_cfg.lookSensitivity * dtScale * (g_cfg.invertLookY ?  1.0f : -1.0f);
                SendLook(dx, dy);
            }
        } else {
            // Classic (PS2 DualShock 2): Left Stick Y uses native MFWD/MBACK actions (no PS2_LSTICK), X turns via SendLook;
            // Right Stick = Free Look when L1 not held, Target Switch when L1 held.
            g_blockFreeLookEntry = false;
            *g_pPadLeftX = 0.0f;
            *g_pPadLeftY = 0.0f;
            *g_pPadRightX = 0.0f;
            *g_pPadRightY = 0.0f;
            if (doLook && fabsf(lx) > 0.0f) SendLook(lx * 12.0f * g_cfg.lookSensitivity * dtScale, 0.0f);
            bool l1Held = BtnDown(g_xiCurr, XINPUT_GAMEPAD_LEFT_SHOULDER);
            if (doLook && (fabsf(rx) > 0.0f || fabsf(ry) > 0.0f)) {
                float crx = ApplyAimCurve(rx);
                float cry = ApplyAimCurve(ry);
                float xMult = l1Held ? 24.0f : 14.0f;
                float dx = crx * xMult * g_cfg.lookSensitivity * dtScale * (g_cfg.invertLookX ? -1.0f :  1.0f);
                float dy = l1Held ? 0.0f : (cry * 11.0f * g_cfg.lookSensitivity * dtScale * (g_cfg.invertLookY ?  1.0f : -1.0f));
                SendLook(dx, dy);
            }
        }

        uint32_t fullSynth = btns | stickBits;
        if (!doLook) {
            // Once per 60Hz game frame: advance prev and update curr cleanly (releasing cleared bits!)
            g_synthPadButtonsPrev = g_synthPadButtonsCurr;
            g_synthPadButtonsCurr = fullSynth;
        }
        *g_pPadButtonsPrev = (*g_pPadButtonsPrev & ~PAD_SYNTH_MASK) | g_synthPadButtonsPrev;
        *g_pPadButtonsCurr = (*g_pPadButtonsCurr & ~PAD_SYNTH_MASK) | fullSynth;

        // Ensure CPlayer's stick-velocity & camera-mode fields don't block DoPeek (0x4A1454 & 0x58EAE9) when stationary or peeking!
        uint8_t* player = *g_ppLocalPlayer;
        if (player && ((stickBits & PS2_LSTICK) == 0 || peekHeld)) {
            *(volatile float*)(player + 0x498) = 0.0f;
            *(volatile float*)(player + 0x49C) = 0.0f;
            if (g_activeDevice == ActiveDevice::Controller) {
                *(volatile uint32_t*)(player + 0x87C) = 1;
            }
        }
    } else {
        g_blockFreeLookEntry  = false;
        g_synthPadButtonsPrev = 0;
        g_synthPadButtonsCurr = 0;
        *g_pPadButtonsCurr &= ~PAD_SYNTH_MASK;
        *g_pPadButtonsPrev &= ~PAD_SYNTH_MASK;
    }
}

static void InjectMenuKeyCode(uint32_t kc) {
    for (int i = 0; i < 10; ++i) {
        volatile uint32_t* slot = (volatile uint32_t*)(ADDR_KeyboardSlots + i * 12);
        if (slot[0] == kc) { slot[1] = 1; return; }
        if (slot[0] == 0xFFu) {
            slot[0] = kc;
            slot[1] = 1;
            slot[2] = 0;
            return;
        }
    }
}

static void ClearMenuKeyCode(uint32_t kc) {
    for (int i = 0; i < 10; ++i) {
        volatile uint32_t* slot = (volatile uint32_t*)(ADDR_KeyboardSlots + i * 12);
        if (slot[0] == kc) {
            slot[0] = 0xFFu;
            slot[1] = 0;
            slot[2] = 0;
            return;
        }
    }
}

static PFN_ThisCallVoid g_origPostInput = nullptr;
static void __fastcall Hook_PostInput(void* t) {
    g_lastPostInputTick = GetTickCount();
    if (g_origPostInput) g_origPostInput(t);
    InjectPadFrame(true);
    // Inject Enter (0x415) / Esc (0x3E8) into 0x725698 on menu A/B edges so screens that read
    // the raw key table directly (e.g. Scene Failed / Mission Summary) respond to controller A & B.
    int32_t curMenu = *g_pCurrentMenuId;
    bool sceneFailedActive = ((int32_t)(g_sceneFailedUntil - GetTickCount()) > 0) || (*(volatile int32_t*)0x007C9974 == 1);
    if (g_xiConnected && (curMenu != -1 || *g_pInputEnabled == 0 || sceneFailedActive) && !g_joyOverlayOpen && !(curMenu == 18 && *g_pControlsMenuRow == 4)) {
        if ((g_menuEdges & XINPUT_GAMEPAD_A) || g_sfEnterFrames > 0) InjectMenuKeyCode(0x415u);
        if ((g_menuEdges & XINPUT_GAMEPAD_B) || g_sfEscFrames > 0)   InjectMenuKeyCode(0x3E8u);
        if (sceneFailedActive) {
            if (BtnDown(g_xiCurr, XINPUT_GAMEPAD_A)) *g_pPadButtonsCurr |= PS2_SCENE_OK;
            if (BtnDown(g_xiCurr, XINPUT_GAMEPAD_B)) *g_pPadButtonsCurr |= PS2_SQUARE;
        } else {
            if (g_menuEdges & XINPUT_GAMEPAD_A) *g_pPadButtonsCurr |= PS2_SCENE_OK;
            if (g_menuEdges & XINPUT_GAMEPAD_B) *g_pPadButtonsCurr |= PS2_SQUARE;
        }
    }
}

// 0x005EE3F0 = mov eax,[0x007CF2D4] (gamepad-camera mode). Peek only works in mode 0; tank-turn actions 21/22 only in mode 1.
static int __cdecl Hook_GetCamMode() {
    int real = *(volatile int*)0x007CF2D4;
    uintptr_t ra = (uintptr_t)__builtin_return_address(0);
    if (ra == 0x00461719) return 0; // PEEKL/PEEKR
    return real;
}

static void __fastcall Hook_EnterFreeLook(void* playerThis) {
    if (g_blockFreeLookEntry) return;
    if (g_origEnterFreeLook) g_origEnterFreeLook(playerThis);
}

static int __cdecl Hook_IsPadConnected() {
    return g_origIsPadConnected ? g_origIsPadConnected() : 0;
}

// Verified manhunt.exe 0x00461C00: isHeld != 0 -> button currently held; isHeld == 0 -> single-frame button-down edge!
static int __cdecl Hook_GetActionState(int actionId, int isHeld) {
    // Mask our synthetic pad bits out of 0x725684/88 while calling original GetActionState so Keyboard/Mouse
    // bindings are checked cleanly without colliding with any user controls.cfg joystick bitmasks
    uint32_t savedCurr = *g_pPadButtonsCurr;
    uint32_t savedPrev = *g_pPadButtonsPrev;
    *g_pPadButtonsCurr = savedCurr & ~PAD_SYNTH_MASK;
    *g_pPadButtonsPrev = savedPrev & ~PAD_SYNTH_MASK;
    int r = g_origGetActionState ? g_origGetActionState(actionId, isHeld) : 0;
    *g_pPadButtonsCurr = savedCurr;
    *g_pPadButtonsPrev = savedPrev;
    if (r) return 1;
    if (!g_xiConnected || *g_pInputEnabled == 0 || *g_pCurrentMenuId != -1) return 0;

    if (isHeld != 0 || actionId == ACT_PEEK_LEFT || actionId == ACT_PEEK_RIGHT) {
        int res = EvalActionOnState(actionId, g_xiCurr, g_isSprinting) ? 1 : 0;
        if (res && actionId == ACT_LIGHT_ATTACK) g_actLatched[ACT_LIGHT_ATTACK] = false;
        return res;
    }
    if (actionId >= 0 && actionId < 48 && g_actLatched[actionId]) {
        uintptr_t ra = (uintptr_t)__builtin_return_address(0);
        if (actionId == ACT_LIGHT_ATTACK && (ra == 0x0046139A || ra == 0x00461442)) {
            g_actLatched[actionId] = false;
        }
        return 1;
    }
    return 0;
}

// ============================================================================
// Menu Navigation (All Menus + Settings + Controls 5th Row + Exit Yes/No Modal)
// ============================================================================
static bool NavRepeat(int idx, bool held) {
    DWORD now = GetTickCount();
    if (!held) { g_navHeld[idx] = false; return false; }
    if (!g_navHeld[idx]) {
        g_navHeld[idx] = true;
        g_lastNavTick[idx] = now + (DWORD)g_cfg.menuRepeatDelay;
        return true;
    }
    if ((int32_t)(now - g_lastNavTick[idx]) >= 0) {
        g_lastNavTick[idx] = now + (DWORD)g_cfg.menuRepeatRate;
        return true;
    }
    return false;
}

static int PadMenuUp() {
    if (!g_xiConnected) return 0;
    float ly = NormAxis(g_xiCurr.Gamepad.sThumbLY, g_cfg.stickDeadzone);
    float lx = NormAxis(g_xiCurr.Gamepad.sThumbLX, g_cfg.stickDeadzone);
    bool upHeld = BtnDown(g_xiCurr, XINPUT_GAMEPAD_DPAD_UP) || ly > 0.55f;
    // Exit Yes/No popup (flag 0x7C8758) toggles its 2 choices only via Up/Down, so map Left to Up there
    if (*(volatile int32_t*)0x007C8758 != 0) upHeld = upHeld || BtnDown(g_xiCurr, XINPUT_GAMEPAD_DPAD_LEFT) || lx < -0.55f;
    return NavRepeat(0, upHeld) ? 1 : 0;
}

static int PadMenuDown() {
    if (!g_xiConnected) return 0;
    float ly = NormAxis(g_xiCurr.Gamepad.sThumbLY, g_cfg.stickDeadzone);
    float lx = NormAxis(g_xiCurr.Gamepad.sThumbLX, g_cfg.stickDeadzone);
    bool dnHeld = BtnDown(g_xiCurr, XINPUT_GAMEPAD_DPAD_DOWN) || ly < -0.55f;
    if (*(volatile int32_t*)0x007C8758 != 0) dnHeld = dnHeld || BtnDown(g_xiCurr, XINPUT_GAMEPAD_DPAD_RIGHT) || lx > 0.55f;
    return NavRepeat(1, dnHeld) ? 1 : 0;
}

static int PadMenuLeft() {
    if (!g_xiConnected) return 0;
    float lx = NormAxis(g_xiCurr.Gamepad.sThumbLX, g_cfg.stickDeadzone);
    return NavRepeat(2, BtnDown(g_xiCurr, XINPUT_GAMEPAD_DPAD_LEFT) || lx < -0.55f) ? 1 : 0;
}

static int PadMenuRight() {
    if (!g_xiConnected) return 0;
    float lx = NormAxis(g_xiCurr.Gamepad.sThumbLX, g_cfg.stickDeadzone);
    return NavRepeat(3, BtnDown(g_xiCurr, XINPUT_GAMEPAD_DPAD_RIGHT) || lx > 0.55f) ? 1 : 0;
}

static int PadMenuConfirm() {
    if (!g_xiConnected) return 0;
    return (g_menuEdges & XINPUT_GAMEPAD_A) ? 1 : 0;
}

static int PadMenuBack() {
    if (!g_xiConnected) return 0;
    return (g_menuEdges & XINPUT_GAMEPAD_B) ? 1 : 0;
}

static int __cdecl Hook_MenuUp() {
    if (g_joyOverlayOpen) return 0;
    if (g_origMenuUp && g_origMenuUp()) return 1;
    return PadMenuUp();
}

static int __cdecl Hook_MenuDown() {
    if (g_joyOverlayOpen) return 0;
    if (g_origMenuDown && g_origMenuDown()) return 1;
    return PadMenuDown();
}

static int __cdecl Hook_MenuLeft() {
    if (g_joyOverlayOpen) return 0;
    if (g_origMenuLeft && g_origMenuLeft()) return 1;
    return PadMenuLeft();
}

static int __cdecl Hook_MenuRight() {
    if (g_joyOverlayOpen) return 0;
    if (g_origMenuRight && g_origMenuRight()) return 1;
    return PadMenuRight();
}

static int __cdecl Hook_MenuConfirm() {
    if (g_joyOverlayOpen) return 0;
    if (g_origMenuConfirm && g_origMenuConfirm()) return 1;
    return PadMenuConfirm();
}

static int __cdecl Hook_MenuBack() {
    if (g_joyOverlayOpen) return 0;
    if (g_origMenuBack && g_origMenuBack()) return 1;
    return PadMenuBack();
}

// ============================================================================
// Dynamic Tutorial & HUD Prompt Swapping
// ============================================================================
static wchar_t g_promptBuf[512];

static const wchar_t* ResolvePromptToken(const wchar_t* src) {
    if (!src || g_activeDevice != ActiveDevice::Controller) return src;
    bool ps = (EffectiveGlyphStyle() == GlyphStyle::PlayStation);
    bool mod = (g_cfg.preset == ControlPreset::Modern);

    std::wstring s(src);
    auto rep = [&](const wchar_t* from, const wchar_t* to) {
        size_t pos = 0;
        std::wstring f(from), t(to);
        while ((pos = s.find(f, pos)) != std::wstring::npos) {
            s.replace(pos, f.size(), t);
            pos += t.size();
        }
    };
    rep(L"LMB",   mod ? (ps ? L"[R2 / Cross]" : L"[RT / A]")   : (ps ? L"[Cross]" : L"[A]"));
    rep(L"RMB",   mod ? (ps ? L"[Square]"     : L"[X]")        : (ps ? L"[Square]" : L"[X]"));
    rep(L"SPACE", mod ? (ps ? L"[L2]"         : L"[LT]")       : (ps ? L"[L1]"     : L"[LB]"));
    rep(L"SHIFT", mod ? (ps ? L"[L3]"         : L"[LS]")       : (ps ? L"[R1]"     : L"[RB]"));
    rep(L"~k~~SPRINT~", mod ? (ps ? L"[L3]" : L"[LS]") : (ps ? L"[R1]" : L"[RB]"));
    rep(L"~k~~ACTION~", ps ? L"[Triangle]" : L"[Y]");
    rep(L"~k~~PEEKL~",  mod ? (ps ? L"[L1]" : L"[LB]") : L"[D-Pad Left]");
    rep(L"~k~~PEEKR~",  mod ? (ps ? L"[R1]" : L"[RB]") : L"[D-Pad Right]");
    rep(L"QUICK 180",   mod ? L"[D-Pad Down]" : (ps ? L"[L2+R2]" : L"[LT+RT]"));

    wcsncpy(g_promptBuf, s.c_str(), 511);
    g_promptBuf[511] = 0;
    return g_promptBuf;
}

static void __cdecl Hook_PrintString(const wchar_t* str, float x, float y, float sx, float sy, int a6, float wrap) {
    if (!str) return;
    MEMORY_BASIC_INFORMATION mbi = {};
    if (!VirtualQuery(str, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return;
    if (wcsstr(str, L"Scene Failed") || wcsstr(str, L"Quit to menu") || wcsstr(str, L"Continue [ENTER]")) {
        g_sceneFailedUntil = GetTickCount() + 250;
    }
    const wchar_t* out = ResolvePromptToken(str);
    if (g_origPrintString && out) g_origPrintString(out, x, y, sx, sy, a6, wrap);
}

// ============================================================================
// GDI+ & Live RenderWare D3D8 2560x1440 HD Two-Column VHS Controller Settings
// (Hooks live *(IDirect3DDevice8**)0x00824448 directly — ZERO dummy HWND/device!)
// ============================================================================
namespace gdi {
    struct GdiplusStartupInput { UINT32 GdiplusVersion; void* DebugEventCallback; BOOL SuppressBackgroundThread; BOOL SuppressExternalCodecs; };
    typedef int (WINAPI *PFN_Startup)(ULONG_PTR*, const GdiplusStartupInput*, void*);
    typedef int (WINAPI *PFN_CreateFromHDC)(HDC, void**);
    typedef int (WINAPI *PFN_DeleteGraphics)(void*);
    typedef int (WINAPI *PFN_CreateBitmapFromFile)(const WCHAR*, void**);
    typedef int (WINAPI *PFN_DisposeImage)(void*);
    typedef int (WINAPI *PFN_DrawImageRectI)(void*, void*, INT, INT, INT, INT);
    typedef int (WINAPI *PFN_DrawImageRectRectI)(void*, void*, INT, INT, INT, INT, INT, INT, INT, INT, INT, const void*, void*, void*);
    typedef int (WINAPI *PFN_SetInterp)(void*, INT);
    typedef int (WINAPI *PFN_CreateImgAttr)(void**);
    typedef int (WINAPI *PFN_DisposeImgAttr)(void*);
    typedef int (WINAPI *PFN_SetColorMatrix)(void*, INT, BOOL, const float*, const float*, INT);
    static ULONG_PTR g_tok = 0;
    static PFN_CreateFromHDC g_pCreateG = nullptr;
    static PFN_DeleteGraphics g_pDelG = nullptr;
    static PFN_CreateBitmapFromFile g_pLoadBmp = nullptr;
    static PFN_DisposeImage g_pDispImg = nullptr;
    static PFN_DrawImageRectI g_pDrawImg = nullptr;
    static PFN_DrawImageRectRectI g_pDrawImgRect = nullptr;
    static PFN_SetInterp g_pSetInterp = nullptr;
    static PFN_CreateImgAttr g_pCreateAttr = nullptr;
    static PFN_DisposeImgAttr g_pDispAttr = nullptr;
    static PFN_SetColorMatrix g_pSetColorMat = nullptr;
    static void* g_fontBmp = nullptr;
    static bool Init() {
        if (g_tok) return true;
        HMODULE h = LoadLibraryA("gdiplus.dll");
        if (!h) return false;
        auto pStart  = (PFN_Startup)GetProcAddress(h, "GdiplusStartup");
        g_pCreateG   = (PFN_CreateFromHDC)GetProcAddress(h, "GdipCreateFromHDC");
        g_pDelG      = (PFN_DeleteGraphics)GetProcAddress(h, "GdipDeleteGraphics");
        g_pLoadBmp   = (PFN_CreateBitmapFromFile)GetProcAddress(h, "GdipCreateBitmapFromFile");
        g_pDispImg   = (PFN_DisposeImage)GetProcAddress(h, "GdipDisposeImage");
        g_pDrawImg   = (PFN_DrawImageRectI)GetProcAddress(h, "GdipDrawImageRectI");
        g_pDrawImgRect = (PFN_DrawImageRectRectI)GetProcAddress(h, "GdipDrawImageRectRectI");
        g_pSetInterp = (PFN_SetInterp)GetProcAddress(h, "GdipSetInterpolationMode");
        g_pCreateAttr = (PFN_CreateImgAttr)GetProcAddress(h, "GdipCreateImageAttributes");
        g_pDispAttr  = (PFN_DisposeImgAttr)GetProcAddress(h, "GdipDisposeImageAttributes");
        g_pSetColorMat = (PFN_SetColorMatrix)GetProcAddress(h, "GdipSetImageAttributesColorMatrix");
        if (!pStart || !g_pCreateG || !g_pDelG || !g_pLoadBmp || !g_pDispImg || !g_pDrawImg) return false;
        GdiplusStartupInput in = { 1, nullptr, FALSE, FALSE };
        return pStart(&g_tok, &in, nullptr) == 0;
    }
    static void DrawPng(HDC hdc, const std::wstring& path, int x, int y, int w, int h) {
        if (!Init()) return;
        void* gfx = nullptr; void* img = nullptr;
        if (g_pCreateG(hdc, &gfx) == 0 && gfx) {
            if (g_pSetInterp) g_pSetInterp(gfx, 2); // Bilinear (50x faster than HighQualityBicubic)
            if (g_pLoadBmp(path.c_str(), &img) == 0 && img) {
                g_pDrawImg(gfx, img, x, y, w, h);
                g_pDispImg(img);
            }
            g_pDelG(gfx);
        }
    }
    struct GlyphRect { wchar_t ch; int sx, sy, sw, sh; };
    static const GlyphRect* FindGlyph(wchar_t c) {
        if (c >= L'a' && c <= L'z') c = (wchar_t)(c - L'a' + L'A');
        static const GlyphRect kTbl[] = {
            {L'!',56,32,13,92},{L'"',92,32,31,92},{L'#',144,32,50,92},{L'$',219,32,50,92},
            {L'%',285,32,54,92},{L'&',360,32,49,92},{L'\'',427,32,24,92},{L'(',473,32,32,92},
            {L')',526,32,34,92},{L'*',570,32,51,92},{L'+',635,32,52,92},{L',',708,32,22,92},
            {L'-',755,32,52,92},{L'.',829,32,23,92},{L'/',885,32,54,92},
            {L'0',14,163,51,83},{L'1',100,163,32,83},{L'2',165,163,52,83},{L'3',242,163,51,83},
            {L'4',317,163,51,83},{L'5',393,163,52,83},{L'6',469,163,50,83},{L'7',545,163,49,83},
            {L'8',620,163,52,83},{L'9',696,163,50,83},{L':',784,163,22,83},{L';',827,163,24,83},
            {L'<',888,163,47,83},{L'=',958,163,53,83},{L'>',415,795,51,83},
            {L'?',7,291,51,82},{L'@',80,291,52,82},{L'A',152,291,52,82},{L'B',226,291,51,82},
            {L'C',300,291,51,82},{L'D',372,291,52,82},{L'E',446,291,51,82},{L'F',518,291,53,82},
            {L'G',593,291,51,82},{L'H',665,291,52,82},{L'I',748,291,33,82},{L'J',812,291,53,82},
            {L'K',884,291,53,82},{L'L',959,291,50,82},
            {L'M',18,419,52,82},{L'N',90,419,52,82},{L'O',164,419,51,82},{L'P',234,419,52,82},
            {L'Q',306,419,52,82},{L'R',378,419,53,82},{L'S',451,419,51,82},{L'T',524,419,51,82},
            {L'U',596,419,51,82},{L'V',668,419,51,82},{L'W',740,419,52,82},{L'X',809,419,53,82},
            {L'Y',884,419,49,82},{L'Z',954,419,53,82},
        };
        for (const auto& g : kTbl) if (g.ch == c) return &g;
        return nullptr;
    }
    static int MeasureMenuText(const wchar_t* text, int heightPx) {
        if (!text) return 0;
        float scale = (float)heightPx / 82.0f;
        float w = 0.0f;
        for (const wchar_t* p = text; *p; ++p) {
            if (*p == L' ') { w += 22.0f * scale; continue; }
            const GlyphRect* g = FindGlyph(*p);
            w += (g ? ((float)g->sw + 6.0f) : 28.0f) * scale;
        }
        return (int)w;
    }
    static void DrawMenuText(HDC hdc, const std::wstring& fontPath, const wchar_t* text, RECT r, int heightPx, COLORREF col, UINT alignFlags) {
        if (!Init() || !g_pDrawImgRect || !g_pCreateAttr || !g_pSetColorMat || !text) return;
        if (!g_fontBmp) g_pLoadBmp(fontPath.c_str(), &g_fontBmp);
        if (!g_fontBmp) return;
        void* gfx = nullptr; void* attr = nullptr;
        if (g_pCreateG(hdc, &gfx) != 0 || !gfx) return;
        if (g_pSetInterp) g_pSetInterp(gfx, 2); // Bilinear for instant <1ms glyph blitting
        if (g_pCreateAttr(&attr) == 0 && attr) {
            float mat[25] = {};
            mat[0*5+3] = 0.3333f; mat[1*5+3] = 0.3333f; mat[2*5+3] = 0.3333f;
            mat[4*5+0] = GetRValue(col) / 255.0f;
            mat[4*5+1] = GetGValue(col) / 255.0f;
            mat[4*5+2] = GetBValue(col) / 255.0f;
            mat[4*5+4] = 1.0f;
            g_pSetColorMat(attr, 0, TRUE, mat, nullptr, 0);

            float scale = (float)heightPx / 82.0f;
            int lineH = heightPx;
            int totalW = MeasureMenuText(text, heightPx);
            int curX = r.left;
            if (alignFlags & DT_CENTER) curX = r.left + ((r.right - r.left) - totalW) / 2;
            else if (alignFlags & DT_RIGHT) curX = r.right - totalW;
            int curY = (alignFlags & DT_VCENTER) ? (r.top + ((r.bottom - r.top) - lineH) / 2) : r.top;

            for (const wchar_t* p = text; *p; ++p) {
                if (*p == L'\n') {
                    curX = r.left;
                    curY += (int)(lineH * 1.35f);
                    continue;
                }
                if (*p == L' ') { curX += (int)(22.0f * scale); continue; }
                const GlyphRect* g = FindGlyph(*p);
                if (!g) { curX += (int)(28.0f * scale); continue; }
                int dw = std::max(1, (int)(g->sw * scale));
                int dh = std::max(1, (int)(g->sh * scale));
                int dyOff = (g->sh > 85) ? (int)(-3.0f * scale) : 0;
                g_pDrawImgRect(gfx, g_fontBmp, curX, curY + dyOff, dw, dh, g->sx, g->sy, g->sw, g->sh, 2, attr, nullptr, nullptr);
                curX += dw + (int)(6.0f * scale);
            }
            g_pDispAttr(attr);
        }
        g_pDelG(gfx);
    }
}

static IDirect3DTexture8* g_overlayTex = nullptr;
static constexpr int OVW = 1920, OVH = 1080; // Crisp 1080p HD (44% fewer pixels than 1440p for instant updates)
static uint32_t* g_cachedStaticPx = nullptr;
static int       g_cachedStaticKey = -1;
static bool      g_fontLoaded = false;
static bool g_d3d8Hooked = false;

typedef HRESULT (WINAPI *PFN_D3D8EndScene)(IDirect3DDevice8*);
typedef HRESULT (WINAPI *PFN_D3D8Reset)(IDirect3DDevice8*, D3DPRESENT_PARAMETERS*);
static PFN_D3D8EndScene g_origD3D8EndScene = nullptr;
static PFN_D3D8Reset    g_origD3D8Reset    = nullptr;

struct QuadVert { float x, y, z, rhw; DWORD color; float u, v; };
static constexpr DWORD QUADFVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

static void DrawTexQuadD3D8(IDirect3DDevice8* dev, IDirect3DTexture8* tex, float x, float y, float w, float h) {
    QuadVert v[4] = {
        { x - 0.5f,     y - 0.5f,     0.0f, 1.0f, 0xFFFFFFFF, 0.0f, 0.0f },
        { x + w - 0.5f, y - 0.5f,     0.0f, 1.0f, 0xFFFFFFFF, 1.0f, 0.0f },
        { x - 0.5f,     y + h - 0.5f, 0.0f, 1.0f, 0xFFFFFFFF, 0.0f, 1.0f },
        { x + w - 0.5f, y + h - 0.5f, 0.0f, 1.0f, 0xFFFFFFFF, 1.0f, 1.0f },
    };
    DWORD sb = 0;
    bool hasSb = SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL, &sb)) && sb != 0;
    if (hasSb) dev->CaptureStateBlock(sb);

    dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    dev->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    dev->SetTexture(0, tex);
    dev->SetVertexShader(QUADFVF);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(QuadVert));

    if (hasSb) {
        dev->ApplyStateBlock(sb);
        dev->DeleteStateBlock(sb);
    }
}

static void RenderOverlayTexture(IDirect3DDevice8* dev) {
    if (!g_overlayTex) {
        if (FAILED(dev->CreateTexture(OVW, OVH, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_overlayTex))) return;
    }
    if (!g_cachedStaticPx) g_cachedStaticPx = (uint32_t*)malloc((size_t)OVW * OVH * 4);

    bool ps  = (EffectiveGlyphStyle() == GlyphStyle::PlayStation);
    bool mod = (g_cfg.preset == ControlPreset::Modern);
    int staticKey = (ps ? 2 : 0) | (mod ? 1 : 0);

    // Coordinate scaling helper (designed at 2560x1440, rendered at 1920x1080 = 3/4 scale)
    auto sx = [](int v) { return (v * 3) / 4; };
    auto sy = [](int v) { return (v * 3) / 4; };

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = OVW;
    bmi.bmiHeader.biHeight = -OVH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC hdc = CreateCompatibleDC(nullptr);
    HBITMAP hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBm = SelectObject(hdc, hbm);
    uint32_t* px = (uint32_t*)bits;

    auto fillArgb = [&](int x0, int y0, int x1, int y1, uint32_t argb) {
        x0 = std::max(0, x0); y0 = std::max(0, y0);
        x1 = std::min(OVW, x1); y1 = std::min(OVH, y1);
        for (int yy = y0; yy < y1; ++yy) {
            uint32_t* row = px + yy * OVW;
            for (int xx = x0; xx < x1; ++xx) row[xx] = argb;
        }
    };
    auto strokeArgb = [&](int x0, int y0, int x1, int y1, int t, uint32_t argb) {
        fillArgb(x0, y0, x1, y0 + t, argb);
        fillArgb(x0, y1 - t, x1, y1, argb);
        fillArgb(x0, y0, x0 + t, y1, argb);
        fillArgb(x1 - t, y0, x1, y1, argb);
    };

    std::wstring ttfPath = g_assetsDirW + L"manhunt_menu.ttf";
    if (!g_fontLoaded) {
        g_fontLoaded = (AddFontResourceExW(ttfPath.c_str(), FR_PRIVATE, nullptr) > 0);
        Log("[Pad] Loaded manhunt_menu.ttf: %d\n", g_fontLoaded ? 1 : 0);
    }

    SetBkMode(hdc, TRANSPARENT);
    HFONT fRow   = CreateFontW(sy(36), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"ManhuntMenuFont");
    HFONT fSmall = CreateFontW(sy(24), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"ManhuntMenuFont");

    // Cache the static background, panels, controller PNG, and 12-item legend (only rebuilds when Preset/Glyph changes!)
    if (g_cachedStaticKey != staticKey) {
        // Leave top band AND outer margins (left, right, between boxes) 100% transparent so the live VHS menu background shows!
        fillArgb(0, 0, OVW, OVH, 0x00000000u);

        fillArgb(sx(96), sy(184), sx(1244), sy(1292), 0xD408080Bu);
        fillArgb(sx(1296), sy(184), sx(2464), sy(1292), 0xD408080Bu);
        strokeArgb(sx(96), sy(184), sx(1244), sy(1292), 2, 0xFF414146u);
        strokeArgb(sx(1296), sy(184), sx(2464), sy(1292), 2, 0xFF414146u);

        fillArgb(sx(116), sy(1040), sx(1224), sy(1264), 0xE20A0A0Du);
        strokeArgb(sx(116), sy(1040), sx(1224), sy(1264), 2, 0xFF323237u);

        fillArgb(sx(96), sy(1324), sx(1540), sy(1404), 0xC808080Bu);
        fillArgb(sx(2020), sy(1324), sx(2464), sy(1404), 0xC808080Bu);

        SelectObject(hdc, fRow);
        SetTextColor(hdc, RGB(230, 230, 230));
        RECT rh1 = { sx(1336), sy(212), sx(1840), sy(276) };
        RECT rh2 = { sx(1840), sy(212), sx(2424), sy(276) };
        DrawTextW(hdc, ps ? L"PLAYSTATION" : L"XBOX", -1, &rh1, DT_LEFT | DT_SINGLELINE);
        DrawTextW(hdc, mod ? L"MODERN LAYOUT" : L"CLASSIC PS2 LAYOUT", -1, &rh2, DT_RIGHT | DT_SINGLELINE);

        std::wstring padPng = g_assetsDirW + (ps ? L"pad_ps.png" : L"pad_xbox.png");
        gdi::DrawPng(hdc, padPng, sx(1530), sy(272), sx(700), sy(448));

        SelectObject(hdc, fSmall);
        struct BindItem { const wchar_t* glyph; const wchar_t* act; };
        BindItem binds[12] = {
            { ps ? L"ps_cross.png"    : L"xb_a.png",      L"ATTACK / FIRE / EXEC" },
            { ps ? L"ps_square.png"   : L"xb_x.png",      L"STRONG ATT / RELOAD" },
            { ps ? L"ps_triangle.png" : L"xb_y.png",      L"ACTION / USE" },
            { ps ? L"ps_circle.png"   : L"xb_b.png",      L"SWITCH / SWAP WEAPON" },
            { ps ? L"ps_l1.png"       : L"xb_lb.png",     mod ? L"PEEK LEFT" : L"TARGET LOCK" },
            { ps ? L"ps_r1.png"       : L"xb_rb.png",     mod ? L"PEEK RIGHT" : L"SPRINT" },
            { ps ? L"ps_l2.png"       : L"xb_lt.png",     mod ? L"TARGET LOCK" : L"STRAFE LEFT" },
            { ps ? L"ps_r2.png"       : L"xb_rt.png",     mod ? L"FIRE / THROW LURE" : L"STRAFE RIGHT" },
            { ps ? L"ps_l3.png"       : L"xb_ls.png",     mod ? L"MOVE / STRAFE (L3 SPRINT)" : L"MOVE / TANK TURN" },
            { ps ? L"ps_r3.png"       : L"xb_rs.png",     L"CAMERA LOOK (R3 BACK)" },
            { L"dpad_down.png",                           mod ? L"D-PAD L/R PEEK | DOWN 180" : L"D-PAD L/R PEEK" },
            { ps ? L"ps_options.png"  : L"xb_menu.png",   mod ? L"PAUSE MENU" : L"PAUSE | L2+R2 180" }
        };
        for (int i = 0; i < 12; i++) {
            int col = i / 6;
            int row = i % 6;
            int bx = sx(1336 + col * 564);
            int by = sy(748 + row * 82);
            gdi::DrawPng(hdc, g_assetsDirW + L"glyphs\\" + binds[i].glyph, bx, by + sy(4), sx(56), sy(56));
            SetTextColor(hdc, RGB(225, 225, 230));
            RECT ar = { bx + sx(72), by, bx + sx(552), by + sy(64) };
            DrawTextW(hdc, binds[i].act, -1, &ar, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }

        SetTextColor(hdc, RGB(200, 200, 200));
        RECT fl = { sx(96), sy(1332), sx(1520), sy(1400) };
        DrawTextW(hdc, L"D-PAD / ARROWS: SELECT    LEFT / RIGHT: CHANGE", -1, &fl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        gdi::DrawPng(hdc, g_assetsDirW + L"glyphs\\" + (ps ? L"ps_circle.png" : L"xb_b.png"), sx(2040), sy(1338), sx(52), sy(52));
        RECT fr = { sx(2104), sy(1332), sx(2464), sy(1400) };
        DrawTextW(hdc, L"BACK (ESC)", -1, &fr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        auto fixAlphaBox = [&](int x0, int y0, int x1, int y1) {
            for (int yy = y0; yy < y1; ++yy) {
                uint32_t* r = px + yy * OVW;
                for (int xx = x0; xx < x1; ++xx) if ((r[xx] & 0xFF000000u) == 0) r[xx] |= 0xFF000000u;
            }
        };
        fixAlphaBox(sx(1296), sy(184), sx(2464), sy(1292));
        fixAlphaBox(sx(96), sy(1324), sx(1540), sy(1404));
        fixAlphaBox(sx(2020), sy(1324), sx(2464), sy(1404));
        if (g_cachedStaticPx) memcpy(g_cachedStaticPx, px, (size_t)OVW * OVH * 4);
        g_cachedStaticKey = staticKey;
    } else if (g_cachedStaticPx) {
        memcpy(px, g_cachedStaticPx, (size_t)OVW * OVH * 4);
    }

    const wchar_t* labels[10] = {
        L"CONTROL PROFILE", L"GLYPH STYLE", L"INVERT LOOK Y-AXIS",
        L"INVERT LOOK X-AXIS", L"SPRINT MODE (MODERN)", L"VIBRATION",
        L"RIGHT STICK CURVE", L"LOOK SENSITIVITY", L"STICK DEADZONE", L"RESET TO DEFAULTS"
    };
    const wchar_t* descs[10] = {
        L"MODERN: LEFT STICK MOVES/STRAFES (80% SNEAK), L2 LOCKS, R2 FIRES.\nCLASSIC: PS2 DUALSHOCK 2 TANK CONTROLS, L1 LOCKS, R1 SPRINTS.",
        L"SWITCHES ON-SCREEN BUTTON GLYPHS AND CONTROLLER DIAGRAM\nBETWEEN XBOX AND PLAYSTATION INDEPENDENTLY OF PRESET.",
        L"INVERTS VERTICAL RIGHT STICK CAMERA PITCH.",
        L"INVERTS HORIZONTAL RIGHT STICK CAMERA YAW.",
        L"MODERN PRESET ONLY: TOGGLE SPRINTS ON L3 PRESS UNTIL STOP,\nAIM, SNEAK OR MENU. HOLD REQUIRES HOLDING L3.",
        L"TOGGLES CONTROLLER RUMBLE FOR GUNFIRE, MELEE HITS,\nDAMAGE, EXECUTIONS AND ENEMY ALERTS.",
        L"PRECISION: FINE MICRO-AIM NEAR CENTER. LINEAR: 1:1 RESPONSE.\nAGGRESSIVE: FAST SNAP RAMP FOR QUICK CAMERA TURNS.",
        L"ADJUSTS RIGHT STICK CAMERA LOOK SPEED (0.25 - 3.00).",
        L"ADJUSTS ANALOG STICK INNER DEADZONE (0.05 - 0.45).",
        L"RESTORES ALL CONTROLLER SETTINGS TO THEIR DEFAULT VALUES."
    };

    auto drawTogglePills = [&](int y, const wchar_t* const* opts, int count, int activeIdx, bool rowSel) {
        int rightEdge = sx(1200);
        int pillW = (count == 3) ? sx(128) : sx(152);
        int gap = sx(14);
        int startX = rightEdge - (count * pillW + (count - 1) * gap);
        int py0 = y + sy(10), py1 = y + sy(56);
        for (int k = 0; k < count; ++k) {
            int px0 = startX + k * (pillW + gap);
            int px1 = px0 + pillW;
            bool act = (k == activeIdx);
            if (act) fillArgb(px0, py0, px1, py1, 0xFFFFFFFFu);
            SetTextColor(hdc, act ? RGB(10, 10, 12) : (rowSel ? RGB(245, 245, 245) : RGB(195, 195, 200)));
            RECT pr = { px0, py0, px1, py1 };
            DrawTextW(hdc, opts[k], -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    };

    auto drawNativeSlider = [&](int y, float val, float minV, float maxV, bool rowSel) {
        float t = std::clamp((val - minV) / (maxV - minV), 0.0f, 1.0f);
        int barX0 = sx(740), barX1 = sx(1096);
        int barY0 = y + sy(28), barY1 = y + sy(54);
        // '-' and '+' labels + 10 tick marks along top edge (matching native Control Settings sliders)
        SelectObject(hdc, fSmall);
        SetTextColor(hdc, rowSel ? RGB(255, 255, 255) : RGB(210, 210, 215));
        RECT mR = { barX0, y + sy(4), barX0 + sx(32), barY0 };
        RECT pR = { barX1 - sx(32), y + sy(4), barX1, barY0 };
        DrawTextW(hdc, L"-", -1, &mR, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextW(hdc, L"+", -1, &pR, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        for (int tk = 0; tk <= 10; ++tk) {
            int tx = barX0 + (barX1 - barX0) * tk / 10;
            fillArgb(tx, barY0 - sy(8), tx + 2, barY0, 0xFFFFFFFFu);
        }
        fillArgb(barX0, barY0, barX1, barY1, 0xFF0A0A0Cu);
        int fillEnd = barX0 + (int)((barX1 - barX0) * t);
        if (fillEnd > barX0) fillArgb(barX0, barY0, fillEnd, barY1, 0xFFFFFFFFu);
        strokeArgb(barX0, barY0, barX1, barY1, 2, 0xFFFFFFFFu);
        wchar_t numBuf[16];
        swprintf(numBuf, 16, L"%.2f", val);
        RECT nr = { barX1 + sx(12), y + sy(10), sx(1200), y + sy(74) };
        SelectObject(hdc, fRow);
        DrawTextW(hdc, numBuf, -1, &nr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    };

    for (int i = 0; i < 10; i++) {
        int y = sy(206 + i * 78);
        bool rowSel = (i == g_joyMenuRow);
        if (rowSel) {
            fillArgb(sx(112), y, sx(1228), y + sy(66), 0xE8731414u);
        }
        SelectObject(hdc, fRow);
        SetTextColor(hdc, rowSel ? RGB(255, 255, 255) : RGB(200, 200, 205));
        RECT lr = { sx(140), y, sx(720), y + sy(66) };
        DrawTextW(hdc, labels[i], -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(hdc, fSmall);
        if (i == 0) {
            const wchar_t* o[] = { L"MODERN", L"CLASSIC" };
            drawTogglePills(y, o, 2, g_cfg.preset == ControlPreset::Modern ? 0 : 1, rowSel);
        } else if (i == 1) {
            const wchar_t* o[] = { L"AUTO", L"XBOX", L"PS" };
            drawTogglePills(y, o, 3, (int)g_cfg.glyphStyle, rowSel);
        } else if (i == 2) {
            const wchar_t* o[] = { L"OFF", L"ON" };
            drawTogglePills(y, o, 2, g_cfg.invertLookY ? 1 : 0, rowSel);
        } else if (i == 3) {
            const wchar_t* o[] = { L"OFF", L"ON" };
            drawTogglePills(y, o, 2, g_cfg.invertLookX ? 1 : 0, rowSel);
        } else if (i == 4) {
            const wchar_t* o[] = { L"HOLD", L"TOGGLE" };
            drawTogglePills(y, o, 2, g_cfg.sprintMode == SprintMode::Toggle ? 1 : 0, rowSel);
        } else if (i == 5) {
            const wchar_t* o[] = { L"OFF", L"ON" };
            drawTogglePills(y, o, 2, g_cfg.vibration ? 1 : 0, rowSel);
        } else if (i == 6) {
            const wchar_t* o[] = { L"PREC", L"LINEAR", L"AGGR" };
            drawTogglePills(y, o, 3, (int)g_cfg.aimCurve, rowSel);
        } else if (i == 7) {
            drawNativeSlider(y, g_cfg.lookSensitivity, 0.25f, 3.00f, rowSel);
        } else if (i == 8) {
            drawNativeSlider(y, g_cfg.stickDeadzone, 0.05f, 0.45f, rowSel);
        } else {
            gdi::DrawPng(hdc, g_assetsDirW + L"glyphs\\" + (ps ? L"ps_cross.png" : L"xb_a.png"), sx(985), y + sy(9), sx(48), sy(48));
            SelectObject(hdc, fRow);
            RECT vr = { sx(1040), y, sx(1200), y + sy(66) };
            DrawTextW(hdc, L"/ ENTER", -1, &vr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    SelectObject(hdc, fSmall);
    SetTextColor(hdc, RGB(215, 215, 215));
    RECT dr = { sx(140), sy(1068), sx(1200), sy(1248) };
    DrawTextW(hdc, descs[g_joyMenuRow], -1, &dr, DT_LEFT | DT_WORDBREAK);

    for (int yy = sy(184); yy < sy(1292); ++yy) {
        uint32_t* r = px + yy * OVW;
        for (int xx = sx(96); xx < sx(1244); ++xx) {
            if ((r[xx] & 0xFF000000u) == 0) r[xx] |= 0xFF000000u;
        }
    }

    D3DLOCKED_RECT lr = {};
    if (SUCCEEDED(g_overlayTex->LockRect(0, &lr, nullptr, 0))) {
        for (int y = 0; y < OVH; y++) memcpy((uint8_t*)lr.pBits + y * lr.Pitch, px + y * OVW, OVW * 4);
        g_overlayTex->UnlockRect(0);
    }

    DeleteObject(fRow); DeleteObject(fSmall);
    SelectObject(hdc, oldBm);
    DeleteObject(hbm);
    DeleteDC(hdc);
    g_overlayDirty = false;
}

static HRESULT WINAPI Hook_D3D8Reset(IDirect3DDevice8* dev, D3DPRESENT_PARAMETERS* pp) {
    if (g_overlayTex) { g_overlayTex->Release(); g_overlayTex = nullptr; }
    g_overlayDirty = true;
    return g_origD3D8Reset(dev, pp);
}

static bool g_overlayDrawnThisFrame = false;

static HRESULT WINAPI Hook_D3D8EndScene(IDirect3DDevice8* dev) {
    if (dev && g_joyOverlayOpen && !g_overlayDrawnThisFrame && (*g_pCurrentMenuId == 18 || *g_pCurrentMenuId == 10)) {
        D3DVIEWPORT8 vp = {};
        if (SUCCEEDED(dev->GetViewport(&vp)) && vp.Width > 0 && vp.Height > 0) {
            if (g_overlayDirty || !g_overlayTex) RenderOverlayTexture(dev);
            if (g_overlayTex) DrawTexQuadD3D8(dev, g_overlayTex, 0.0f, 0.0f, (float)vp.Width, (float)vp.Height);
        }
    }
    g_overlayDrawnThisFrame = false;
    return g_origD3D8EndScene(dev);
}

static void HookD3D8DeviceIfReady() {
    if (g_d3d8Hooked) return;
    IDirect3DDevice8* dev = *g_ppRwD3D8Device;
    if (!dev) return;
    void** vtbl = *(void***)dev;
    if (!vtbl) return;
    DWORD oldProt = 0;
    // IDirect3DDevice8: Reset = vtbl[14], EndScene = vtbl[35] (verified at manhunt.exe 0x00642A57: call [ecx+0x8C])
    if (VirtualProtect(&vtbl[14], 24 * sizeof(void*), PAGE_READWRITE, &oldProt)) {
        g_origD3D8Reset    = (PFN_D3D8Reset)vtbl[14];
        g_origD3D8EndScene = (PFN_D3D8EndScene)vtbl[35];
        vtbl[14] = (void*)&Hook_D3D8Reset;
        vtbl[35] = (void*)&Hook_D3D8EndScene;
        VirtualProtect(&vtbl[14], 24 * sizeof(void*), oldProt, &oldProt);
        g_d3d8Hooked = true;
        Log("[Pad] Hooked live RenderWare IDirect3DDevice8 Reset/EndScene cleanly (0x%p)\n", dev);
    }
}

// ============================================================================
// Native Controls Menu 5th Item ("CONTROLLER SETUP") & Overlay Input
// ============================================================================
static void AdjustJoyOption(int row, int dir) {
    switch (row) {
        case 0: g_cfg.preset          = (ControlPreset)(((int)g_cfg.preset + dir + 2) % 2); break;
        case 1: g_cfg.glyphStyle      = (GlyphStyle)(((int)g_cfg.glyphStyle + dir + 3) % 3); break;
        case 2: g_cfg.invertLookY     = !g_cfg.invertLookY; break;
        case 3: g_cfg.invertLookX     = !g_cfg.invertLookX; break;
        case 4: g_cfg.sprintMode      = (SprintMode)(((int)g_cfg.sprintMode + dir + 2) % 2); break;
        case 5: g_cfg.vibration       = !g_cfg.vibration; if (!g_cfg.vibration) SetMotors(0.0f, 0.0f); else { SetMotors(0.55f, 0.55f); Sleep(90); SetMotors(0.0f, 0.0f); } break;
        case 6: g_cfg.aimCurve        = (AimCurve)(((int)g_cfg.aimCurve + dir + 3) % 3); break;
        case 7: g_cfg.lookSensitivity = std::clamp(g_cfg.lookSensitivity + dir * 0.10f, 0.25f, 3.00f); break;
        case 8: g_cfg.stickDeadzone   = std::clamp(g_cfg.stickDeadzone + dir * 0.02f, 0.05f, 0.45f); break;
        case 9: g_cfg = Config(); break; // Reset to Defaults
    }
    SaveConfig();
}

static void HandleJoystickMenuInput() {
    // Keyboard keycodes in Manhunt's 0x00725698 table: 0x3FB=Up, 0x3FC=Down, 0x3FD=Left, 0x3FE=Right, 0x3E8=Esc, 0x415=Enter
    bool up      = PadMenuUp() != 0    || NavRepeat(4, EngineKeyHeld(0x3FBu));
    bool down    = PadMenuDown() != 0  || NavRepeat(5, EngineKeyHeld(0x3FCu));
    bool left    = PadMenuLeft() != 0  || NavRepeat(6, EngineKeyHeld(0x3FDu));
    bool right   = PadMenuRight() != 0 || NavRepeat(7, EngineKeyHeld(0x3FEu));
    bool confirm = PadMenuConfirm() != 0 || EngineKeyEdgeDown(0x415u);
    bool back    = PadMenuBack() != 0    || EngineKeyEdgeDown(0x3E8u);

    // Mouse hover & click using Manhunt's actual normalized in-game cursor (0x007C8FC0, 0x007C8FC4)
    bool lClickNow = (*g_pMouseButtons & 1u) != 0;
    bool lClickEdge = lClickNow && !g_prevLClick;
    g_prevLClick = lClickNow;

    if (GameIsForeground()) {
        static float s_prevOverlayCursorX = -1.0f, s_prevOverlayCursorY = -1.0f;
        float mx = *(volatile float*)0x007C8FC0;
        float my = *(volatile float*)0x007C8FC4;
        bool moved = (s_prevOverlayCursorX >= 0.0f) &&
                     (fabsf(mx - s_prevOverlayCursorX) > 0.0005f || fabsf(my - s_prevOverlayCursorY) > 0.0005f);
        s_prevOverlayCursorX = mx;
        s_prevOverlayCursorY = my;
        float ox = mx * 2560.0f;
        float oy = my * 1440.0f;
        for (int i = 0; i < 10; ++i) {
            float ry = 206.0f + i * 78.0f;
            if (ox >= 112.0f && ox <= 1228.0f && oy >= ry && oy <= ry + 66.0f) {
                if (moved && g_joyMenuRow != i) { g_joyMenuRow = i; g_overlayDirty = true; }
                if (lClickEdge) {
                    g_joyMenuRow = i;
                    AdjustJoyOption(i, (ox < 960.0f && (i == 7 || i == 8)) ? -1 : 1);
                }
            }
        }
        if (lClickEdge && ox >= 2000.0f && ox <= 2480.0f && oy >= 1320.0f && oy <= 1420.0f) {
            back = true;
        }
    }

    if (back)    { g_joyOverlayOpen = false; SaveConfig(); return; }
    if (up)      { g_joyMenuRow = (g_joyMenuRow + 9) % 10; g_overlayDirty = true; }
    if (down)    { g_joyMenuRow = (g_joyMenuRow + 1) % 10; g_overlayDirty = true; }
    if (left)    { AdjustJoyOption(g_joyMenuRow, -1); }
    if (right || confirm) { AdjustJoyOption(g_joyMenuRow, 1); }
}

static bool IsMouseOverControllerSetupRow(bool* outMoved) {
    if (outMoved) *outMoved = false;
    if (!GameIsForeground()) return false;
    static float s_prevRowCursorX = -1.0f, s_prevRowCursorY = -1.0f;
    float nx = *(volatile float*)0x007C8FC0;
    float ny = *(volatile float*)0x007C8FC4;
    if (outMoved && s_prevRowCursorX >= 0.0f &&
        (fabsf(nx - s_prevRowCursorX) > 0.0005f || fabsf(ny - s_prevRowCursorY) > 0.0005f)) {
        *outMoved = true;
    }
    s_prevRowCursorX = nx;
    s_prevRowCursorY = ny;
    return nx >= 0.08f && nx <= 0.85f && ny >= 0.655f && ny <= 0.735f;
}

// Hook on CFEP_SettingsControls::Update (0x005FEC30)
static int __cdecl Hook_ControlsMenuUpdate() {
    if (g_joyOverlayOpen) {
        HandleJoystickMenuInput();
        return 1;
    }

    bool lClickNow = (*g_pMouseButtons & 1u) != 0;
    bool lClickEdge = lClickNow && !g_prevLClick;
    bool moved = false;
    bool overRow4 = IsMouseOverControllerSetupRow(&moved);
    if (moved && overRow4) {
        *g_pControlsMenuRow = 4;
    }

    // Check Confirm (A / Enter / Left Click) when row 4 ("CONTROLLER SETUP") is selected!
    bool confirmRow4 = (*g_pControlsMenuRow == 4) &&
                       (PadMenuConfirm() != 0 || EngineKeyEdgeDown(0x415u) || (lClickEdge && overRow4));
    g_prevLClick = lClickNow;

    if (confirmRow4) {
        g_joyOverlayOpen = true;
        g_overlayDirty   = true;
        return 1;
    }

    int ret = g_origControlsMenuUpdate ? g_origControlsMenuUpdate() : 1;
    // Preserve row 4 if mouse didn't move onto rows 0..3
    if (overRow4 && moved) {
        *g_pControlsMenuRow = 4;
    }
    return ret;
}

// Hook on CFEP_SettingsControls::Draw (0x005FEDD0) — draws "CONTROLLER SETUP" AFTER all 4 native items & sliders!
// Hook on CFEP_SettingsControls::Draw (0x005FEDD0) — draws "CONTROLLER SETUP" AFTER all 4 native items & sliders!
static int __cdecl Hook_ControlsMenuDraw() {
    if (g_joyOverlayOpen) {
        // Draw ONLY the native top running timer + title (0x005D5740) without drawing the 4 old control items underneath!
        typedef const wchar_t* (__thiscall *PFN_GetLoc)(void*, const char*);
        typedef void (__cdecl *PFN_MenuHeader)(const wchar_t*);
        const wchar_t* title = ((PFN_GetLoc)0x004937E0)((void*)0x00725A38, "CONTMOD");
        ((PFN_MenuHeader)0x005D5740)(title);
        // Draw our overlay here (BEFORE the native menu cursor is drawn) so the in-game cursor appears ON TOP!
        IDirect3DDevice8* dev = *g_ppRwD3D8Device;
        if (dev) {
            D3DVIEWPORT8 vp = {};
            if (SUCCEEDED(dev->GetViewport(&vp)) && vp.Width > 0 && vp.Height > 0) {
                if (g_overlayDirty || !g_overlayTex) RenderOverlayTexture(dev);
                if (g_overlayTex) {
                    DrawTexQuadD3D8(dev, g_overlayTex, 0.0f, 0.0f, (float)vp.Width, (float)vp.Height);
                    g_overlayDrawnThisFrame = true;
                }
            }
        }
        return 1;
    }
    int ret = g_origControlsMenuDraw ? g_origControlsMenuDraw() : 1;

    if (g_origRowBox && g_origMenuText) {
        float rx  = *g_pMenuRowX;
        float ry  = 0.68f;
        float rsx = *g_pMenuRowScaleX;
        float rsy = *g_pMenuRowScaleY;
        *g_pMenuRowSelectable = 1;
        int selected = (*g_pControlsMenuRow == 4) ? 1 : 0;
        g_origRowBox(L"CONTROLLER SETUP", rx, ry, rsx, rsy, selected);
        g_origMenuText(L"CONTROLLER SETUP", rx, ry, rsx, rsy);
    }
    return ret;
}

static void __cdecl Hook_MenuDraw() {
    g_lastMenuDrawTick = GetTickCount();
    HookD3D8DeviceIfReady();
    PumpSynthKeyUp();
    // Paused / modal screens may not run the gameplay frame hook: guarantee one fresh XInput poll per menu draw.
    if (!g_polledThisTick) PollXInputOncePerFrame();
    g_polledThisTick = false;

    static int32_t s_prevMenuId = -1;
    int32_t curMenu = *g_pCurrentMenuId;
    if (curMenu == 18 && s_prevMenuId != 18) {
        *g_pControlsMenuRow = 0; // Always start at the top row when entering Controls menu
        GetCursorPos(&g_lastCursor);
    }
    s_prevMenuId = curMenu;
    if (curMenu != -1) {
        SetMotors(0.0f, 0.0f);
        // Real mouse movement/click hands control back to the mouse; otherwise kill the engine's "mouse active" flag
        // (0x7C8F84) so hover logic can't snap the selection back to the row under a parked cursor.
        static POINT s_cur = { -1, -1 };
        POINT p;
        if (GetCursorPos(&p)) {
            if ((p.x != s_cur.x || p.y != s_cur.y) && s_cur.x != -1 && (int32_t)(g_synthMouseUntil - GetTickCount()) <= 0)
                g_activeDevice = ActiveDevice::KeyboardMouse;
            s_cur = p;
        }
        if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) && GameIsForeground()) g_activeDevice = ActiveDevice::KeyboardMouse;
        if ((int32_t)(g_synthMouseUntil - GetTickCount()) <= 0 && (fabsf(*g_pMouseDeltaX) > 0.001f || fabsf(*g_pMouseDeltaY) > 0.001f)) {
            g_activeDevice = ActiveDevice::KeyboardMouse;
        }
        if (g_activeDevice == ActiveDevice::Controller) {
            *(volatile uint32_t*)0x007C8F84 = 0;
            *g_pMenuMouseMoved  = 0;
            *g_pMenuMouseActive = 0;
        }
    }
    if (curMenu != 18 && curMenu != 10) {
        g_joyOverlayOpen = false;
    }

    bool sceneFailedActive = ((int32_t)(g_sceneFailedUntil - GetTickCount()) > 0);
    bool injectedA = false, injectedB = false;
    if (g_xiConnected && (curMenu != -1 || *g_pInputEnabled == 0 || sceneFailedActive) && !g_joyOverlayOpen && !(curMenu == 18 && *g_pControlsMenuRow == 4)) {
        if (g_menuEdges & XINPUT_GAMEPAD_A) { InjectMenuKeyCode(0x415u); injectedA = true; }
        if (g_menuEdges & XINPUT_GAMEPAD_B) { InjectMenuKeyCode(0x3E8u); injectedB = true; }
    }
    if (g_xiConnected && sceneFailedActive) {
        if (BtnDown(g_xiCurr, XINPUT_GAMEPAD_A)) *g_pPadButtonsCurr |= PS2_SCENE_OK;
        if (BtnDown(g_xiCurr, XINPUT_GAMEPAD_B)) *g_pPadButtonsCurr |= PS2_SQUARE;
        if (injectedA) {
            TriggerSceneFailedKey(VK_RETURN, 0x1C);
        }
        if (injectedB) {
            TriggerSceneFailedKey(VK_ESCAPE, 0x01);
        }
    }

    if (g_origMenuDraw) g_origMenuDraw();

    if (injectedA && !sceneFailedActive) ClearMenuKeyCode(0x415u);
    if (injectedB && !sceneFailedActive) ClearMenuKeyCode(0x3E8u);

    if (curMenu == 18 || curMenu == 10) {
        bool f10Now = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
        bool yShortcut = !g_joyOverlayOpen && g_xiConnected && (g_menuEdges & XINPUT_GAMEPAD_Y);
        if ((f10Now && !g_prevF10) || yShortcut) {
            g_joyOverlayOpen = !g_joyOverlayOpen;
            g_overlayDirty = true;
        }
        g_prevF10 = f10Now;

        if (g_joyOverlayOpen && curMenu == 10) {
            HandleJoystickMenuInput();
        }
    }
    g_menuEdges = 0;
}

// ============================================================================
// Initialization
// ============================================================================
static DWORD WINAPI InitThread(LPVOID hMod) {
    char modPath[MAX_PATH] = {};
    GetModuleFileNameA((HMODULE)hMod, modPath, MAX_PATH);
    std::string dir(modPath);
    size_t sl = dir.find_last_of("\\/");
    if (sl != std::string::npos) dir = dir.substr(0, sl);
    g_iniPath = dir + "\\ManhuntHDRemasterPad.ini";
    g_txdPath = dir + "\\ManhuntHDRemasterPad.txd";
    std::string ad = dir + "\\pad_assets\\";
    g_assetsDirW = std::wstring(ad.begin(), ad.end());

    char tmp[MAX_PATH] = {};
    if (GetTempPathA(MAX_PATH, tmp)) {
        std::string lp = std::string(tmp) + "ManhuntHDRemasterPad.log";
        g_log = fopen(lp.c_str(), "w");
    }
    Log("[Pad] ManhuntHDRemasterPad v2.1.0.0 starting...\n");
    LoadConfig();
    InitXInput();

    static const uint8_t sigAction[7] = { 0x53,0x56,0x57,0x55,0x83,0xEC,0x2C };
    static const uint8_t sigFreeL[5]  = { 0xE8,0x27,0xF9,0xFF,0xFF };
    static const uint8_t sigPad[7]    = { 0x83,0x3D,0x10,0x57,0x72,0x00,0x00 };
    static const uint8_t sigFrame[5]  = { 0xE8,0x8B,0xA1,0x01,0x00 };
    static const uint8_t sigMenuD[10] = { 0x53,0x55,0x83,0xEC,0x74,0xE8,0x86,0x3D,0x00,0x00 };
    static const uint8_t sigCtrlU[7]  = { 0x53,0x55,0xBB,0x98,0x8A,0x7C,0x00 };
    static const uint8_t sigCtrlD[8]  = { 0x53,0x56,0x8B,0x0D,0x18,0x87,0x7C,0x00 };
    static const uint8_t sigPrn[8]    = { 0x8B,0x44,0x24,0x08,0x8B,0x54,0x24,0x0C };

    // Resolve native menu helpers directly (no need to detour RowBox/MenuText — we call them from Hook_ControlsMenuDraw!)
    g_origRowBox   = (PFN_RowBox)  ADDR_RowBox;
    g_origMenuText = (PFN_MenuText)ADDR_MenuText;

    // Expand CFEP_SettingsControls row range from 0..3 (4 items) to 0..4 (5 items: row 4 = CONTROLLER SETUP)
    PatchByteVerified(ADDR_ControlsUpWrapByte,   0x03, 0x04, "ControlsUpWrap(3->4)");
    PatchByteVerified(ADDR_ControlsDownWrapByte, 0x04, 0x05, "ControlsDownWrap(4->5)");

    g_origGetActionState     = (PFN_GetActionState)InstallHook    (ADDR_GetActionState,     (void*)Hook_GetActionState,     sigAction, 7, -1, "GetActionState");
    g_origEnterFreeLook      = (PFN_ThisCallVoid)  InstallCallHook(ADDR_EnterFreeLookCall,  (void*)Hook_EnterFreeLook,      sigFreeL,         "EnterFreeLookCall");
    static const uint8_t sigPost[5] = { 0xE8,0x72,0xC4,0xFF,0xFF };
    static const uint8_t sigCam[5]  = { 0xA1,0xD4,0xF2,0x7C,0x00 };
    g_origPostInput = (PFN_ThisCallVoid)InstallCallHook(0x004C18C9, (void*)Hook_PostInput, sigPost, "PostInput(0x4BDD40)");
    InstallHook(0x005EE3F0, (void*)Hook_GetCamMode, sigCam, 5, -1, "GetCamMode");
    g_origIsPadConnected     = (PFN_IntVoid)       InstallHook    (ADDR_IsPadConnected,     (void*)Hook_IsPadConnected,     sigPad,    7, -1, "IsPadConnected");
    g_origGameFrame          = (PFN_Void)          InstallCallHook(ADDR_GameFrameCall,      (void*)Hook_GameFrame,          sigFrame,         "GameFrameCall");
    g_origMenuDraw           = (PFN_Void)          InstallHook    (ADDR_MenuDraw,           (void*)Hook_MenuDraw,           sigMenuD, 10,  5, "MenuDraw");
    g_origControlsMenuUpdate = (PFN_IntVoid)       InstallHook    (ADDR_ControlsMenuUpdate, (void*)Hook_ControlsMenuUpdate, sigCtrlU,  7, -1, "ControlsMenuUpdate");
    g_origControlsMenuDraw   = (PFN_IntVoid)       InstallHook    (ADDR_ControlsMenuDraw,   (void*)Hook_ControlsMenuDraw,   sigCtrlD,  8, -1, "ControlsMenuDraw");
    g_origPrintString        = (PFN_PrintString)   InstallHook    (ADDR_CFontPrintString,   (void*)Hook_PrintString,        sigPrn,    8, -1, "CFontPrintString");

    g_origMenuUp      = (PFN_IntVoid)InstallHook(ADDR_MenuUp,      (void*)Hook_MenuUp,      nullptr,  8,  3, "MenuUp");
    g_origMenuDown    = (PFN_IntVoid)InstallHook(ADDR_MenuDown,    (void*)Hook_MenuDown,    nullptr,  8,  3, "MenuDown");
    g_origMenuLeft    = (PFN_IntVoid)InstallHook(ADDR_MenuLeft,    (void*)Hook_MenuLeft,    nullptr,  8,  3, "MenuLeft");
    g_origMenuRight   = (PFN_IntVoid)InstallHook(ADDR_MenuRight,   (void*)Hook_MenuRight,   nullptr,  8,  3, "MenuRight");
    g_origMenuConfirm = (PFN_IntVoid)InstallHook(ADDR_MenuConfirm, (void*)Hook_MenuConfirm, nullptr, 10,  5, "MenuConfirm");
    g_origMenuBack    = (PFN_IntVoid)InstallHook(ADDR_MenuBack,    (void*)Hook_MenuBack,    nullptr, 11,  6, "MenuBack");

    static const uint8_t sigMeleePed[5]  = { 0xE8, 0x8D, 0xE4, 0xFF, 0xFF };
    static const uint8_t sigMeleeWall[5] = { 0xE8, 0xAE, 0xE0, 0xFE, 0xFF };
    g_origMeleeHitPed  = (PFN_MeleeHitPed) InstallCallHook(0x004F494E, (void*)Hook_MeleeHitPed,  sigMeleePed,  "MeleeHitPed");
    g_origMeleeHitWall = (PFN_MeleeHitWall)InstallCallHook(0x004F48ED, (void*)Hook_MeleeHitWall, sigMeleeWall, "MeleeHitWall");

    Log("[Pad] Initialization complete.\n");
    return 0;
}

} // namespace mh

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        InitializeCriticalSection(&mh::g_cs);
        CreateThread(nullptr, 0, mh::InitThread, hModule, 0, nullptr);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (mh::g_log) fclose(mh::g_log);
        DeleteCriticalSection(&mh::g_cs);
    }
    return TRUE;
}
