// leftauto_logic.h - test 20 (Jay): an automatic gun in the left hand fired one shot a pull. The game's fire controller repeats an automatic gun by itself, at
// the gun's own pace, while its trigger-down time (+0x198) is not -1. It takes that time from action 0xA1, the RIGHT trigger, for both controllers: the left
// gun's was put back to -1 in every update. Decided here, before each update of the left controller. Pure.
#pragma once

namespace dlvr::leftauto {

constexpr float kUp = -1.0f;                          // the game's own "the trigger is up"
constexpr unsigned long long kFreshMs = 200;          // the left trigger was read this lately, else the game's value stands

inline bool Automatic(int fireType) { return fireType == 3 || fireType == 4; }   // +0x54: 1 single, 2 burst, 3 and 4 repeat (+DA309F, +DA330C)

enum class Down { Leave, Start, Clear };
// held = the left trigger is this gun's; at = the controller's +0x198 now. The right trigger never runs a left automatic.
inline Down Decide(bool ours, bool held, unsigned long long readAgoMs, int fireType, float at)
{
    if (!ours || readAgoMs > kFreshMs || !Automatic(fireType)) { return Down::Leave; }
    if (held) { return at == kUp ? Down::Start : Down::Leave; }
    return at == kUp ? Down::Leave : Down::Clear;
}

}  // namespace dlvr::leftauto
