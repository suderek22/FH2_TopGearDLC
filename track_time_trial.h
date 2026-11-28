#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace TrackTimeTrial {
struct Point {
    double x;
    double y;
    double z;
};

struct CircuitRoute {
    Point points[22];
};

// Ordered gates sampled from native Top Gear ribbon_00 Track.geo and converted to FH2 world axes.
inline const CircuitRoute& Route() {
    static const CircuitRoute route = {{
        {280.626, -0.024, 196.092},
        {191.158, 0.205, 200.944},
        {101.713, 0.123, 206.204},
        {13.577, 0.170, 221.260},
        {-70.148, 1.105, 252.811},
        {-154.164, 1.709, 283.070},
        {-241.772, 0.910, 269.336},
        {-262.402, 0.312, 197.900},
        {-202.971, 0.236, 130.882},
        {-125.487, 0.213, 89.791},
        {-116.248, 0.320, 22.521},
        {-203.288, 0.255, 34.394},
        {-290.397, 0.218, 50.769},
        {-379.983, 0.351, 52.344},
        {-469.567, 0.650, 54.037},
        {-559.148, 0.853, 55.883},
        {-640.503, 0.757, 38.132},
        {-679.545, 0.436, 91.427},
        {-610.576, -0.080, 143.070},
        {-525.790, -0.730, 172.037},
        {-440.992, -0.621, 200.973},
        {-356.185, -0.082, 229.882},
    }};
    return route;
}

inline std::size_t RoutePointCount() {
    return sizeof(Route().points) / sizeof(Route().points[0]);
}
inline const Point& RoutePoint(std::size_t index) { return Route().points[index]; }
inline std::size_t CheckpointCount() { return RoutePointCount() - 1; }
inline Point Start() { return RoutePoint(0); }
inline Point Finish() { return RoutePoint(CheckpointCount()); }
inline double TriggerRadius() { return 12.0; }
inline double Distance(const Point& left, const Point& right) {
    const double x = left.x - right.x;
    const double y = left.y - right.y;
    const double z = left.z - right.z;
    return std::sqrt(x * x + y * y + z * z);
}

enum class Phase { WaitingForStart, Running, Complete };
struct Update {
    bool started = false;
    bool checkpointPassed = false;
    bool completed = false;
    std::size_t checkpointsPassed = 0;
    uint64_t elapsedMs = 0;
};

class Run {
    Phase phase = Phase::WaitingForStart;
    Point previous = {};
    uint64_t previousAt = 0;
    uint64_t startedAt = 0;
    std::size_t checkpointsPassed = 0;
    bool hasPrevious = false;

    static bool SegmentEnters(const Point& from, const Point& to, const Point& target,
                              double radius, double& time) {
        const double fx = from.x - target.x;
        const double fy = from.y - target.y;
        const double fz = from.z - target.z;
        const double dx = to.x - from.x;
        const double dy = to.y - from.y;
        const double dz = to.z - from.z;
        const double a = dx * dx + dy * dy + dz * dz;
        const double c = fx * fx + fy * fy + fz * fz - radius * radius;
        if (c <= 0) {
            time = 0;
            return true;
        }
        if (a <= 1e-12) return false;
        const double b = 2.0 * (fx * dx + fy * dy + fz * dz);
        const double discriminant = b * b - 4.0 * a * c;
        if (discriminant < 0) return false;
        const double entry = (-b - std::sqrt(discriminant)) / (2.0 * a);
        const double exit = (-b + std::sqrt(discriminant)) / (2.0 * a);
        if (exit < 0 || entry > 1) return false;
        time = entry < 0 ? 0 : entry;
        return true;
    }

    static uint64_t InterpolateTime(uint64_t from, uint64_t to, double fraction) {
        if (to < from) return from;
        return from + static_cast<uint64_t>(static_cast<double>(to - from) * fraction);
    }

public:
    Phase CurrentPhase() const { return phase; }
    std::size_t CheckpointsPassed() const { return checkpointsPassed; }
    Point NextTarget() const {
        if (phase == Phase::Running && checkpointsPassed < CheckpointCount())
            return RoutePoint(checkpointsPassed + 1);
        return Finish();
    }

    Update Sample(double x, double y, double z, uint64_t now) {
        Update update;
        const Point current = {x, y, z};
        const Point from = hasPrevious ? previous : current;
        const uint64_t fromAt = hasPrevious ? previousAt : now;
        double fraction = 0;

        if (phase == Phase::Complete) {
            if (Distance(current, Finish()) > TriggerRadius()) {
                phase = Phase::WaitingForStart;
                checkpointsPassed = 0;
            }
        } else if (phase == Phase::WaitingForStart &&
            SegmentEnters(from, current, Start(), TriggerRadius(), fraction)) {
            startedAt = InterpolateTime(fromAt, now, fraction);
            phase = Phase::Running;
            update.started = true;
        } else if (phase == Phase::Running) {
            const Point target = RoutePoint(checkpointsPassed + 1);
            if (SegmentEnters(from, current, target, TriggerRadius(), fraction)) {
                ++checkpointsPassed;
                update.checkpointPassed = true;
                if (checkpointsPassed == CheckpointCount()) {
                    const uint64_t finishedAt = InterpolateTime(fromAt, now, fraction);
                    update.elapsedMs = finishedAt >= startedAt ? finishedAt - startedAt : 0;
                    phase = Phase::Complete;
                    update.completed = true;
                }
            }
        }

        previous = current;
        previousAt = now;
        hasPrevious = true;
        update.checkpointsPassed = checkpointsPassed;
        return update;
    }

    void ResetSample() { hasPrevious = false; }
    void Reset() {
        phase = Phase::WaitingForStart;
        previous = {};
        previousAt = 0;
        startedAt = 0;
        checkpointsPassed = 0;
        hasPrevious = false;
    }
};
}
