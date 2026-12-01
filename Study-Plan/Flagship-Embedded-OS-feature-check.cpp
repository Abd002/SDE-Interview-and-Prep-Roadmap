// Feasibility check: every modern C++ feature in the kernel plan, built for
// Cortex-M4F with -fno-exceptions -fno-rtti and no heap.
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>

using namespace std::chrono_literals;

// enum class + strong types + user-defined literals
enum class Status : std::uint8_t { Ok, Limit, Access, Id };
struct Priority { std::uint8_t v; constexpr auto operator<=>(const Priority&) const = default; };
struct TaskId { std::uint8_t v; };
constexpr Priority operator""_prio(unsigned long long p) { return Priority{static_cast<std::uint8_t>(p)}; }

// concepts
template <class T>
concept TaskBody = requires { { T::run() } -> std::same_as<void>; };

// a task as a type (static configuration)
template <TaskBody Body, Priority P, std::size_t StackBytes, bool Extended = false>
struct Task {
    static_assert(std::has_single_bit(StackBytes), "MPU regions must be a power of two");
    static_assert(StackBytes >= 256, "stack too small");
    static constexpr Priority priority = P;
    static constexpr std::size_t stack = StackBytes;
    static constexpr bool extended = Extended;
    alignas(StackBytes) static inline std::array<std::byte, StackBytes> stack_mem{};   // MPU-aligned stack
    static void entry() { Body::run(); }
};

// variadic templates + fold expressions + consteval validation
template <class... Tasks>
struct Os {
    static constexpr std::size_t count = sizeof...(Tasks);
    static consteval bool priorities_unique() {
        std::array<std::uint8_t, count> p{Tasks::priority.v...};
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t j = i + 1; j < count; ++j)
                if (p[i] == p[j]) return false;
        return true;
    }
    static_assert(priorities_unique(), "two tasks share a priority (BCC1 needs unique priorities)");
    static constexpr std::size_t total_stack = (Tasks::stack + ...);
    static constexpr std::size_t extended_tasks = ((Tasks::extended ? 1u : 0u) + ...);
    static constexpr std::array<void (*)(), count> entries{&Tasks::entry...};
};

// CRTP driver with zero virtual calls + if constexpr
template <class Derived>
struct Uart {
    void write(std::span<const std::byte> data) {
        for (auto b : data) static_cast<Derived*>(this)->put(b);
    }
};
template <std::uintptr_t Base>
struct StmUart : Uart<StmUart<Base>> {
    void put(std::byte b) {
        if constexpr (Base != 0) {
            auto* dr = reinterpret_cast<volatile std::uint32_t*>(Base + 0x04);
            *dr = std::to_integer<std::uint32_t>(b);
        }
    }
};

// RAII resource guard (priority ceiling), [[nodiscard]], atomics
inline std::atomic<std::uint32_t> ceiling{0};
class ResourceGuard {
public:
    explicit ResourceGuard(Priority c) : saved_(ceiling.exchange(c.v, std::memory_order_acq_rel)) {}
    ~ResourceGuard() { ceiling.store(saved_, std::memory_order_release); }
    ResourceGuard(const ResourceGuard&) = delete;
    ResourceGuard& operator=(const ResourceGuard&) = delete;
private:
    std::uint32_t saved_;
};

[[nodiscard]] constexpr std::expected<TaskId, Status> activate(std::uint8_t id, std::size_t n) {
    if (id >= n) [[unlikely]] return std::unexpected(Status::Id);
    return TaskId{id};
}

// constexpr CRC table generated at compile time
constexpr auto crc32_table = [] {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        t[i] = c;
    }
    return t;
}();
static_assert(crc32_table[1] == 0x77073096u);

// designated initializers + chrono durations + structured bindings
struct AlarmCfg { TaskId task; std::chrono::milliseconds period; bool cyclic; };
constinit AlarmCfg blink_alarm{.task = TaskId{0}, .period = 500ms, .cyclic = true};

// variant + optional + bit_cast + byteswap
struct Event { std::uint32_t mask; };
using Msg = std::variant<Event, Status>;
std::optional<std::uint32_t> event_mask(const Msg& m) {
    if (auto* e = std::get_if<Event>(&m)) return e->mask;
    return std::nullopt;
}

struct Blink { static void run() {} };
struct Comm  { static void run() {} };
using System = Os<Task<Blink, 2_prio, 1024>, Task<Comm, 5_prio, 2048, true>>;
static_assert(System::total_stack == 3072 && System::extended_tasks == 1);

extern "C" int main() {
    StmUart<0x40011000> uart;                      // USART1 on STM32F4
    std::array<std::byte, 2> hello{std::byte{'O'}, std::byte{'K'}};
    uart.write(hello);
    {
        ResourceGuard g{7_prio};
    }
    auto [task, period, cyclic] = blink_alarm;
    auto r = activate(task.v, System::count);
    float f = 1.5f;
    auto bits = std::bit_cast<std::uint32_t>(f);
    auto be = std::byteswap(bits);
    for (auto e : System::entries) e();
    auto m = event_mask(Msg{Event{0x4}});
    return (r ? 0 : 1) + static_cast<int>(period.count() & 1) + (cyclic ? 0 : 1) + static_cast<int>(be & 0) + (m ? 0 : 1);
}
