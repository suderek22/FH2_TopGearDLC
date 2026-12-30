#include "..\track_bucket_list.h"
#include <cassert>
#include <cstring>
#include <vector>

int main() {
    assert(TrackBucketList::IsBucketListActivationFlow("bucket_list_activation.root"));
    assert(!TrackBucketList::IsBucketListActivationFlow("race_trigger_activation.root"));
    assert(!TrackBucketList::IsBucketListActivationFlow(nullptr));
    const char* bucketListFlow = "bucket_list_activation.root";
    assert(std::strcmp(TrackBucketList::RedirectDunsfoldActivation(bucketListFlow, true),
                      TrackBucketList::SoloPowerLapSignupFlow) == 0);
    assert(TrackBucketList::RedirectDunsfoldActivation(bucketListFlow, false) == bucketListFlow);
    const char* otherFlow = "race_trigger_activation.root";
    assert(TrackBucketList::RedirectDunsfoldActivation(otherFlow, true) == otherFlow);
    assert(TrackBucketList::RedirectDunsfoldActivation(nullptr, true) == nullptr);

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
