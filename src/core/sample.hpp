#pragma once

#include <vector>
#include <cstddef>

namespace ScarfSparrow
{
  using Sample = unsigned short;
  using SampleU32 = decltype(0xFFffFFffu);

  struct SampleInfo
  {
    unsigned hz;
  };

  constexpr float sampleToUnit(Sample s)
  {
    return static_cast<short>(s) / 32767.f;
  }
  constexpr Sample sampleFromUnitChecked(float x)
  {
    return static_cast<Sample>(x > 1.0f ? 32767.f : (x < -1.0f ? -32767.f : x * 32767.f));
  }
  constexpr Sample sampleFromUnit(float x)
  {
    return static_cast<Sample>(x * 32767.f);
  }
  constexpr float sampleToVolume(Sample x)
  {
    return (x&127u) / 127.f;
  }
  float sampleToFrequency(Sample s) noexcept;

  class Sample32Ring
  {
  private:
    static constexpr unsigned Limit = 131072;
    std::vector<Sample> bits;
    std::size_t wpos = 0;
    std::size_t rpos = 0;

  public:
    Sample32Ring();
    bool empty() const noexcept;
    std::size_t size() const noexcept;
    void take(SampleU32 const* samples, std::size_t count) noexcept;
    void give(SampleU32* sample, std::size_t count) noexcept;
    Sample pop() noexcept;
    void push(Sample s) noexcept;

  private:
    void add_one(SampleU32 x) noexcept;
    SampleU32 remove_one() noexcept;
  };
}
