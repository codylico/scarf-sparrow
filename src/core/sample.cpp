#include "sample.hpp"
#include "../flac/api.hpp"
#include <array>
#include <limits>
#include <cmath>
#include <cstddef>

namespace ScarfSparrow
{
  static constexpr std::array<float,12> sample_pitches = {{
      0.5946035f, 0.6299605f,
      0.6674199f, 0.7071067f,
      0.7491535f,
      0.7937005f, 0.8408964f,
      0.8908987f, 0.9438743f,
      1.0, 1.0594631f,
      1.1224620f
    }};
  static constexpr float sample_AZero = (440.f / 32.f);

#pragma region "ScarfSparrow/Sample32Ring / methods"
  Sample32Ring::Sample32Ring()
    : bits(Limit, 0)
  {
  }

  bool Sample32Ring::empty() const noexcept
  {
    return rpos - wpos < std::numeric_limits<std::size_t>::max()/2;
  }
  std::size_t Sample32Ring::size() const noexcept
  {
    return wpos - rpos;
  }

  void Sample32Ring::take(SampleU32 const* samples, std::size_t count) noexcept
  {
    for (std::size_t i = 0; i < count; ++i)
      add_one(samples[i]);
  }

  void Sample32Ring::give(SampleU32* samples, std::size_t count) noexcept
  {
    for (std::size_t i = 0; i < count; ++i)
      samples[i] = remove_one();
  }

  Sample Sample32Ring::pop() noexcept
  {
    if (empty())
      return 0;
    Sample const out = bits[rpos % Limit];
    rpos += 1;
    return out;
  }
  void Sample32Ring::push(Sample s) noexcept
  {
    if (wpos - rpos >= bits.size())
      return;
    bits[wpos%Limit] = s;
    wpos += 1;
  }

  void Sample32Ring::add_one(SampleU32 x) noexcept
  {
    bits[wpos%Limit] = static_cast<Sample>(x>>16);
    wpos += 1;
  }

  SampleU32 Sample32Ring::remove_one() noexcept
  {
    SampleU32 const out = Flac::frame_extend(bits[rpos%Limit], 16);
    rpos += 1;
    return out;
  }
#pragma endregion

#pragma region "ScarfSparrow/Sample / namespace-local"
  float sampleToFrequency(Sample s) noexcept
  {
    auto const note = (s&255u);
    return std::ldexp(sample_pitches[note%12] * sample_AZero, static_cast<int>(note)/12);
  }
#pragma endregion
}
