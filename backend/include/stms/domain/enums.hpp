#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace stms::domain {

// ---------------------------------------------------------------------------
// Enumerations shared by the engine, persistence and API layers. Every enum
// has a stable string form because those strings are part of the JSON API and
// the SQLite CHECK constraints.
// ---------------------------------------------------------------------------

enum class VehicleType { Car, Bus, Ambulance, FireEngine, Police, Motorcycle };
enum class VehicleStatus { Scheduled, Approaching, Waiting, Crossing, Completed, Cancelled };
enum class SignalState { Red, Green, Yellow, AllRed };
enum class SignalStrategy { FixedTime, Adaptive, EmergencyPriority };
enum class SimulationStatus { Created, Running, Paused, Completed, Stopped, Interrupted };
enum class EventType {
    VehicleSpawned,
    VehicleAdmitted,
    VehicleBlocked,
    VehicleQueued,
    VehicleReleased,
    VehicleCompleted,
    SignalStateChanged,
    SignalPhaseSelected,
    EmergencyPriorityRequested,
    EmergencyPriorityServed,
    MetricsSnapshotCreated
};

inline constexpr std::array<VehicleType, 6> kAllVehicleTypes = {
    VehicleType::Car,        VehicleType::Bus,       VehicleType::Ambulance,
    VehicleType::FireEngine, VehicleType::Police,    VehicleType::Motorcycle};

inline constexpr std::array<std::string_view, 6> kVehicleTypeNames = {
    "CAR", "BUS", "AMBULANCE", "FIRE_ENGINE", "POLICE", "MOTORCYCLE"};

inline constexpr std::array<std::string_view, 6> kVehicleStatusNames = {
    "SCHEDULED", "APPROACHING", "WAITING", "CROSSING", "COMPLETED", "CANCELLED"};

inline constexpr std::array<std::string_view, 4> kSignalStateNames = {
    "RED", "GREEN", "YELLOW", "ALL_RED"};

inline constexpr std::array<std::string_view, 3> kSignalStrategyNames = {
    "FIXED_TIME", "ADAPTIVE", "EMERGENCY_PRIORITY"};

inline constexpr std::array<std::string_view, 6> kSimulationStatusNames = {
    "CREATED", "RUNNING", "PAUSED", "COMPLETED", "STOPPED", "INTERRUPTED"};

inline constexpr std::array<std::string_view, 11> kEventTypeNames = {
    "VEHICLE_SPAWNED", "VEHICLE_ADMITTED", "VEHICLE_BLOCKED", "VEHICLE_QUEUED",
    "VEHICLE_RELEASED", "VEHICLE_COMPLETED", "SIGNAL_STATE_CHANGED",
    "SIGNAL_PHASE_SELECTED", "EMERGENCY_PRIORITY_REQUESTED",
    "EMERGENCY_PRIORITY_SERVED", "METRICS_SNAPSHOT_CREATED"};

template <typename Enum, std::size_t N>
std::string_view enum_name(Enum value, const std::array<std::string_view, N>& names) {
    const auto index = static_cast<std::size_t>(value);
    return index < N ? names[index] : std::string_view{"UNKNOWN"};
}

inline std::string_view to_string(VehicleType value) { return enum_name(value, kVehicleTypeNames); }
inline std::string_view to_string(VehicleStatus value) { return enum_name(value, kVehicleStatusNames); }
inline std::string_view to_string(SignalState value) { return enum_name(value, kSignalStateNames); }
inline std::string_view to_string(SignalStrategy value) { return enum_name(value, kSignalStrategyNames); }
inline std::string_view to_string(SimulationStatus value) { return enum_name(value, kSimulationStatusNames); }
inline std::string_view to_string(EventType value) { return enum_name(value, kEventTypeNames); }

template <typename Enum, std::size_t N>
std::optional<Enum> enum_from(std::string_view text, const std::array<std::string_view, N>& names) {
    for (std::size_t i = 0; i < N; ++i) {
        if (names[i] == text) return static_cast<Enum>(i);
    }
    return std::nullopt;
}

inline std::optional<VehicleType> vehicle_type_from(std::string_view text) {
    return enum_from<VehicleType>(text, kVehicleTypeNames);
}
inline std::optional<SignalStrategy> signal_strategy_from(std::string_view text) {
    return enum_from<SignalStrategy>(text, kSignalStrategyNames);
}
inline std::optional<SignalState> signal_state_from(std::string_view text) {
    return enum_from<SignalState>(text, kSignalStateNames);
}
inline std::optional<SimulationStatus> simulation_status_from(std::string_view text) {
    return enum_from<SimulationStatus>(text, kSimulationStatusNames);
}
inline std::optional<EventType> event_type_from(std::string_view text) {
    return enum_from<EventType>(text, kEventTypeNames);
}

inline bool is_emergency_vehicle(VehicleType type) {
    return type == VehicleType::Ambulance || type == VehicleType::FireEngine ||
           type == VehicleType::Police;
}

}  // namespace stms::domain
