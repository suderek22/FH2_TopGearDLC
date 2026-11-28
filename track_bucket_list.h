#pragma once
#include "track_ownership.h"
#include <cstdint>

namespace TrackBucketList {
constexpr uint32_t TestChallengeId = 77;
// FH2 1.0.0.64 native profile writer, after its progress-row update.
constexpr uintptr_t ProgressUpdateSite = 0x44347e;
// The native NewProfile_BucketListProgress row stores Completed at this offset.
constexpr size_t CompletedOffset = 0x20c;

inline bool IsTestChallengeCompleted(uintptr_t row) {
    uint32_t challengeId = 0;
    uint8_t completed = 0;
    return TrackOwnership::Read(row, &challengeId, sizeof challengeId) &&
        challengeId == TestChallengeId &&
        TrackOwnership::Read(row + CompletedOffset, &completed, sizeof completed) &&
        completed != 0;
}
}
