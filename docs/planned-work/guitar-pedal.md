# Plan: guitar effect pedal

Status: **planned, not started.** Indexed in [README.md](README.md).

## Goal

A mono effect pedal on the Pico, built on Consulate: guitar in, processed sound out, with knobs and a footswitch.

## Effects

| Effect | Difficulty on the RP2040 |
|--------|--------------------------|
| Distortion, overdrive, fuzz | easy: a lookup table or clamp per sample |
| Tremolo | easy: multiply by a slow waveform |
| Delay, echo | easy: a circular buffer; about 2 s of 16-bit mono at 44.1 kHz fits in RAM |
| Chorus, flanger | moderate: a short delay with a moving read position (interpolator) |
| Reverb, pitch shifting | hard: simple forms only, with no floating-point hardware |

At 125 MHz and 44.1 kHz there are about 2,800 cycles per sample on each core.

## Hardware

- An input stage: a high-impedance op-amp buffer that shifts the signal to mid-supply (a pickup cannot drive the ADC).
- Converters: the built-in ADC and PWM output for the first prototype (noticeably noisy), then an external I2S codec.
- Potentiometers on spare ADC pins, and a footswitch with true or buffered bypass.

## What the library provides

DMA completion interrupts, ADC capture through DMA, the PIO assembler and I2S over PIO are in (Phases 2.1-2.3 and 2.5 of
[../parity-roadmap.md](../parity-roadmap.md)), along with PWM output, core 1 launch, and the hardware divider and
interpolators (Phase 1.2). None of the DMA and I2S work has run on a board yet: check `demo/adc_dma` and `demo/i2s` first.

## Order of work

1. ADC in, PWM out, passed straight through using DMA.
2. Distortion, then delay, with knobs and the footswitch.
3. Tremolo and chorus.
4. Replace ADC and PWM with the I2S codec.

## Done when

- The pedal passes audio with no audible dropouts, bypass works, and at least distortion and delay are adjustable from
  the knobs.

## Note

Develop with headphones or a small amp at low volume: a bug can produce very loud noise.
