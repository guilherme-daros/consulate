#ifndef CONSULATE_RP2040_HAL_INTERP_HPP
#define CONSULATE_RP2040_HAL_INTERP_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/svd/Sio.hpp"

// RP2040 SIO interpolators (datasheet 2.3.1.6). Each core has two, INTERP0 and INTERP1, with two lanes each.
//
// A lane takes an accumulator, shifts it right, keeps bits mask_lsb..mask_msb (optionally sign-extending from
// mask_msb) and adds its BASE. The "full" result adds BASE2 and both lanes' shifted and masked values. Reading a pop
// result also writes each lane's result back to its accumulator; reading a peek result changes nothing.
//
// Only INTERP0 can blend (linear interpolation between BASE0 and BASE1) and only INTERP1 can clamp (limit lane 0 to
// BASE0..BASE1).
//
// The state lives in the hardware: an interrupt handler that uses an interpolator which the interrupted code also uses
// must save() it first and restore() it after.
//
//   auto interp = rp2040::hal::Interp<0>{};
//   interp.reset();
//   interp.configure<0>({.shift = 4u, .mask_msb = 7u});
//   interp.set_accum<0>(sample);
//   const auto index = interp.peek<0>();

namespace rp2040::hal {

struct InterpLane {
  std::uint8_t shift = 0u;      // right shift, 0..31
  std::uint8_t mask_lsb = 0u;   // lowest bit kept, 0..31
  std::uint8_t mask_msb = 31u;  // highest bit kept, 0..31
  // Sign-extend from mask_msb. It also makes clamping compare as signed (lane 0's flag) and blending treat BASE0 and
  // BASE1 as signed (lane 1's flag).
  bool is_signed = false;
  bool cross_input = false;     // take the other lane's accumulator as input
  bool cross_result = false;    // on pop, write the other lane's result to this accumulator
  bool add_raw = false;         // the lane result adds the unshifted, unmasked accumulator; the full result does not
  std::uint8_t force_msb = 0u;  // 0..3, ORed into result bits 29:28 (e.g. to point into flash or SRAM)

  // The SIO.INTERPx_CTRL_LANEy value.
  [[nodiscard]] constexpr std::uint32_t ctrl() const noexcept {
    return (std::uint32_t{shift} & 31u) | ((std::uint32_t{mask_lsb} & 31u) << 5u) |
           ((std::uint32_t{mask_msb} & 31u) << 10u) | (std::uint32_t{is_signed} << 15u) |
           (std::uint32_t{cross_input} << 16u) | (std::uint32_t{cross_result} << 17u) |
           (std::uint32_t{add_raw} << 18u) | ((std::uint32_t{force_msb} & 3u) << 19u);
  }
};

struct InterpState {
  std::uint32_t accum0, accum1, base0, base1, base2, ctrl0, ctrl1;
};

template <unsigned Index, typename AtomicOps = mmio::Rp2040AtomicOps>
class Interp {
  static_assert(Index < 2u, "each core has two interpolators");

 public:
  using SioRegs = regs::svd::Sio<AtomicOps>;

  Interp() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : sio_(regs::svd::sio()) {}
  explicit Interp(SioRegs& sio) noexcept : sio_(sio) {}

  // Zero accumulators and bases; both lanes pass all 32 bits through.
  void reset() const noexcept { restore({0u, 0u, 0u, 0u, 0u, InterpLane{}.ctrl(), InterpLane{}.ctrl()}); }

  template <unsigned Lane>
    requires(Lane < 2u)
  void configure(const InterpLane& lane) const noexcept {
    ctrl<Lane>().write_raw(lane.ctrl());
  }

  // Blend mode: peek<1>() is BASE0 + (BASE1 - BASE0) * alpha / 256, alpha being the low 8 bits of lane 1's shifted and
  // masked value, and lane 1's is_signed decides whether BASE0 and BASE1 are signed. In this mode peek<0>() returns
  // alpha itself, and peek_full() leaves lane 1 out. Call after configure<0>(), which clears it.
  void enable_blend() const noexcept
    requires(Index == 0u)
  {
    ctrl<0>().write_raw(ctrl<0>().read() | (1u << 21u));
  }

  // Clamp mode: peek<0>() is lane 0's shifted and masked value limited to BASE0..BASE1. Call after configure<0>().
  void enable_clamp() const noexcept
    requires(Index == 1u)
  {
    ctrl<0>().write_raw(ctrl<0>().read() | (1u << 22u));
  }

  template <unsigned Lane>
    requires(Lane < 2u)
  void set_accum(std::uint32_t value) const noexcept {
    accum_reg<Lane>().write_raw(value);
  }
  template <unsigned Lane>
    requires(Lane < 2u)
  [[nodiscard]] std::uint32_t accum() const noexcept {
    return accum_reg<Lane>().read();
  }

  // Bases 0 and 1 belong to the lanes, base 2 to the full result.
  template <unsigned Base>
    requires(Base < 3u)
  void set_base(std::uint32_t value) const noexcept {
    base_reg<Base>().write_raw(value);
  }

  // Adds to an accumulator without a read-modify-write. The hardware register takes 24 bits: `value` must be below
  // 2^24, so there is no negative step. Use set_accum() for those.
  template <unsigned Lane>
    requires(Lane < 2u)
  void add_accum(std::uint32_t value) const noexcept {
    if constexpr (Lane == 0u) {
      pick(sio_.interp0_accum0_add, sio_.interp1_accum0_add).write_raw(value);
    } else {
      pick(sio_.interp0_accum1_add, sio_.interp1_accum1_add).write_raw(value);
    }
  }

  template <unsigned Lane>
    requires(Lane < 2u)
  [[nodiscard]] std::uint32_t peek() const noexcept {
    if constexpr (Lane == 0u) {
      return pick(sio_.interp0_peek_lane0, sio_.interp1_peek_lane0).read();
    } else {
      return pick(sio_.interp0_peek_lane1, sio_.interp1_peek_lane1).read();
    }
  }
  [[nodiscard]] std::uint32_t peek_full() const noexcept {
    return pick(sio_.interp0_peek_full, sio_.interp1_peek_full).read();
  }

  template <unsigned Lane>
    requires(Lane < 2u)
  [[nodiscard]] std::uint32_t pop() const noexcept {
    if constexpr (Lane == 0u) {
      return pick(sio_.interp0_pop_lane0, sio_.interp1_pop_lane0).read();
    } else {
      return pick(sio_.interp0_pop_lane1, sio_.interp1_pop_lane1).read();
    }
  }
  [[nodiscard]] std::uint32_t pop_full() const noexcept {
    return pick(sio_.interp0_pop_full, sio_.interp1_pop_full).read();
  }

  [[nodiscard]] InterpState save() const noexcept {
    return {accum<0>(),           accum<1>(),       base_reg<0>().read(), base_reg<1>().read(),
            base_reg<2>().read(), ctrl<0>().read(), ctrl<1>().read()};
  }

  void restore(const InterpState& state) const noexcept {
    ctrl<0>().write_raw(state.ctrl0);
    ctrl<1>().write_raw(state.ctrl1);
    set_accum<0>(state.accum0);
    set_accum<1>(state.accum1);
    set_base<0>(state.base0);
    set_base<1>(state.base1);
    set_base<2>(state.base2);
  }

 private:
  // The two interpolators' registers are distinct types at distinct addresses.
  template <typename Reg0, typename Reg1>
  static auto& pick(Reg0& interp0, Reg1& interp1) noexcept {
    if constexpr (Index == 0u) {
      return interp0;
    } else {
      return interp1;
    }
  }

  template <unsigned Lane>
  auto& ctrl() const noexcept {
    if constexpr (Lane == 0u) {
      return pick(sio_.interp0_ctrl_lane0, sio_.interp1_ctrl_lane0);
    } else {
      return pick(sio_.interp0_ctrl_lane1, sio_.interp1_ctrl_lane1);
    }
  }
  template <unsigned Lane>
  auto& accum_reg() const noexcept {
    if constexpr (Lane == 0u) {
      return pick(sio_.interp0_accum0, sio_.interp1_accum0);
    } else {
      return pick(sio_.interp0_accum1, sio_.interp1_accum1);
    }
  }
  template <unsigned Base>
  auto& base_reg() const noexcept {
    if constexpr (Base == 0u) {
      return pick(sio_.interp0_base0, sio_.interp1_base0);
    } else if constexpr (Base == 1u) {
      return pick(sio_.interp0_base1, sio_.interp1_base1);
    } else {
      return pick(sio_.interp0_base2, sio_.interp1_base2);
    }
  }

  SioRegs& sio_;
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_INTERP_HPP
