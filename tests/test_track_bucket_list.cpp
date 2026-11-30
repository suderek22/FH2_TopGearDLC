#include "..\track_bucket_list.h"
#include <cassert>
#include <cstring>
#include <vector>

int main() {
    std::vector<unsigned char> row(TrackBucketList::CompletedOffset + 1);
    uint32_t challengeId = TrackBucketList::TestChallengeId;
    std::memcpy(row.data(), &challengeId, sizeof challengeId);
    row[TrackBucketList::CompletedOffset] = 1;
    assert(TrackBucketList::IsTestChallengeCompleted(reinterpret_cast<uintptr_t>(row.data())));

    row[TrackBucketList::CompletedOffset] = 0;
    assert(!TrackBucketList::IsTestChallengeCompleted(reinterpret_cast<uintptr_t>(row.data())));

    row[TrackBucketList::CompletedOffset] = 1;
    challengeId = TrackBucketList::TestChallengeId + 1;
    std::memcpy(row.data(), &challengeId, sizeof challengeId);
    assert(!TrackBucketList::IsTestChallengeCompleted(reinterpret_cast<uintptr_t>(row.data())));
    assert(!TrackBucketList::IsTestChallengeCompleted(0));
}
