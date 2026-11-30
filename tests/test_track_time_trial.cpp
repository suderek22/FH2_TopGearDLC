#include "..\track_time_trial.h"
#include <cassert>

int main() {
    assert(TrackTimeTrial::RoutePointCount() == 22);
    assert(TrackTimeTrial::CheckpointCount() == 21);

    const auto start = TrackTimeTrial::Start();
    const auto finish = TrackTimeTrial::Finish();
    assert(TrackTimeTrial::Distance(start, TrackTimeTrial::RoutePoint(0)) == 0);
    assert(TrackTimeTrial::Distance(finish, TrackTimeTrial::RoutePoint(21)) == 0);
    for (std::size_t left = 0; left < TrackTimeTrial::RoutePointCount(); ++left) {
        for (std::size_t right = left + 2; right < TrackTimeTrial::RoutePointCount(); ++right)
            assert(TrackTimeTrial::Distance(TrackTimeTrial::RoutePoint(left),
                                            TrackTimeTrial::RoutePoint(right)) >
                   2 * TrackTimeTrial::TriggerRadius());
    }

    TrackTimeTrial::Run run;
    auto update = run.Sample(start.x - 20, start.y, start.z, 1000);
    assert(!update.started && !update.completed);
    update = run.Sample(start.x, start.y, start.z, 2000);
    assert(update.started && !update.checkpointPassed && !update.completed);

    run.ResetSample();
    const auto outOfOrder = TrackTimeTrial::RoutePoint(2);
    update = run.Sample(outOfOrder.x, outOfOrder.y, outOfOrder.z, 3000);
    assert(!update.checkpointPassed && !update.completed);
    run.ResetSample();
    update = run.Sample(start.x, start.y, start.z, 4000);
    assert(!update.checkpointPassed && !update.completed);
    assert(run.CheckpointsPassed() == 0);

    for (std::size_t checkpoint = 1; checkpoint <= TrackTimeTrial::CheckpointCount(); ++checkpoint) {
        const auto point = TrackTimeTrial::RoutePoint(checkpoint);
        update = run.Sample(point.x, point.y, point.z, 4000 + checkpoint * 1000);
        assert(update.checkpointPassed);
        assert(update.checkpointsPassed == checkpoint);
        if (checkpoint == TrackTimeTrial::CheckpointCount()) {
            assert(update.completed && update.elapsedMs > 22000 && update.elapsedMs < 24000);
        } else {
            assert(!update.completed);
        }
    }

    assert(run.CurrentPhase() == TrackTimeTrial::Phase::Complete);
    assert(update.checkpointsPassed == TrackTimeTrial::CheckpointCount());
    update = run.Sample(finish.x + 20, finish.y, finish.z, 36000);
    assert(!update.started && !update.checkpointPassed && !update.completed);
    assert(run.CurrentPhase() == TrackTimeTrial::Phase::WaitingForStart);
    update = run.Sample(start.x - 20, start.y, start.z, 38000);
    assert(!update.started);
    update = run.Sample(start.x, start.y, start.z, 39000);
    assert(update.started && run.CheckpointsPassed() == 0);

    run.Reset();
    update = run.Sample(start.x, start.y, start.z, 1000);
    assert(update.started && run.CheckpointsPassed() == 0);
    run.ResetSample();
    update = run.Sample(start.x, start.y, start.z, 8000);
    assert(!update.completed && run.CheckpointsPassed() == 0);
}
