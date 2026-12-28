
#pragma once

#include <vector>
#include <string>
#include <array>
#include <iosfwd>
#include <string_view>

namespace ScarfSparrow::Flac
{
  using SampleU32 = decltype(0xFFffFFffU);

  constexpr SampleU32 rightShift(SampleU32 x, int y)
  {
    return (x >> y) | ((x & ~0x7fFFffFF) ? (~(~0u >> y)) : 0);
  }

  /** @brief Transcoder machine states. */
  enum class State : unsigned char
  {
    /** @brief Signature. */
    None = 0,
    Signature = 1,
    Sync = 2,
    Broken = 3,
    /** @brief Metadata block header. */
    MetaHeader = 4,
    StreamMeta = 5,
    SeekInfo = 6,
    Padding = 7,
    /** @brief Data state boundary. */
    Data_Line = 8,
    Coded = 9,
    BlockSize = 10,
    Hertz = 11,
    TenHertz = 12,
    PrefixChecksum = 13,
    Subframe_Line = 14,
    SubframeInfix = 15,
    Wasted = 16,
    LinearWarmup = 17,
    /** @brief Bit depth of linear predictor coefficients. */
    CoeffBits = 18,
    /** @brief Signed non-negative shift needed for predictions. */
    RightShift = 19,
    /** @brief Predictor coefficients. */
    Coefficients = 20,
    FixedWarmup = 21,
    ResiduePrefix = 22,
    /** @brief Residual parameter. */
    ResidueParameter = 23,
    Fence = 24,
    /** @brief Coded residual. */
    Residue = 25,
    Escape = 26,
    SubframeEnding = 27,
    Const = 28,
    Verbatim = 29,
  };

  constexpr State operator+(State a, int b)
  {
    return static_cast<State>(static_cast<int>(a) + b);
  }

  struct StreamInfo
  {
    unsigned short min_block = 16;
    unsigned short max_block = 65535;
    unsigned char channels = 1;
    unsigned char sample_bits = 16;
    unsigned min_frame = 0;
    unsigned max_frame = 0;
    unsigned hz = 0;
    std::size_t sample_total = 0;
    std::array<unsigned char, 16> md5 = {};
    std::string md5_string() const;
  };

  struct SeekPoint
  {
    std::size_t target = static_cast<std::size_t>(-1);
    unsigned long long offset = 0;
    unsigned short frame_samples = 0;
  };

  enum class FrameChannels : unsigned char
  {
    Mono = 0,
    Stereo,
    Three,
    Four,
    Five,
    Six,
    Seven,
    Eight,
    LeftSide,
    SideRight,
    MidSide,
    MAX
  };
  constexpr bool channel_is_side(FrameChannels ch, unsigned index)
  {
    switch (ch)
    {
    case FrameChannels::MidSide:
    case FrameChannels::LeftSide:
      return index == 1;
    case FrameChannels::SideRight:
      return index == 0;
    default:
      return false;
    }
  }

  constexpr unsigned channel_count(FrameChannels ch)
  {
    switch (ch)
    {
    case FrameChannels::MidSide:
    case FrameChannels::LeftSide:
    case FrameChannels::SideRight:
      return 2;
    default:
      return static_cast<unsigned>(ch) + 1;
    }
  }

  struct FrameInfo
  {
    /** @brief Byte position within full stream. */
    std::size_t fullpos = static_cast<std::size_t>(-1);
    unsigned short block_size = 0;
    FrameChannels channels = FrameChannels::MAX;
    unsigned char sample_bits = 0;
    unsigned hz = 0;
    std::size_t coded = 0;

    SampleU32 extend(SampleU32 u32) const noexcept;
    SampleU32 shrink(SampleU32 u32) const noexcept;
  };

  SampleU32 frame_extend(SampleU32 u32, int sample_bits) noexcept;

  struct TranscodeLog
  {
    std::ostream* log_ptr = nullptr;
    std::size_t fullstart = 0;
    std::size_t fullstop = 128;
    void log(std::size_t fullpos, unsigned char fullbit, std::string_view key, int value);
  };
  struct Transcoder
  {
    State state = {};
    bool last = false;
    bool metalast = false;
    /** @brief Set to true to pause parsing before a frame; auto resets to false. */
    bool frame_latch = false;
    unsigned char sync_crc = 0;
    unsigned char channel_index = 0;
    unsigned char fullbit = 0;
    unsigned short foot_crc = 0;
    unsigned pos = 0;
    unsigned length = 0;
    StreamInfo info;
    FrameInfo frame;
    /** @brief Byte position within full stream. */
    std::size_t fullpos = 0;
    std::size_t sample_pos = 0;
    std::array<unsigned char, 18> stash = {};
    std::vector<SeekPoint> seeks;

    /** @brief Byte position of first frame. */
    std::size_t first_frame = static_cast<std::size_t>(-1);
    std::array<int, 32> coeffs = {};
    std::array<int, 32> past = {};
    std::array<std::vector<SampleU32>, 8> stage;
    TranscodeLog logger = {};

    State trap() noexcept
    {
      state = State::Broken;
      return State::Broken;
    }
    constexpr bool broken() const { return state == State::Broken; }
    void cycleSyncSum(unsigned char ch) noexcept;
    void cycleFootSum(unsigned char ch) noexcept;
    /** @brief Ensure space on the stage for samples. */
    void reserve();
    void record(int past_sample) noexcept;

    void log(std::string_view key, int value);
    void log(std::string_view key, SampleU32 value);

    /**
     * @defgroup stash-alias Stash alias
     *
     * Stash aliases reuse the scratch space (`stash`) for holding subframe parameters.
     */

    /**
     * @ingroup stash-alias
     * @return Bit position within an unaligned integer.
     */
    unsigned char& bitpos() noexcept { return stash[3]; }
    /**
     * @ingroup stash-alias
     * @return Bit position within an unaligned integer.
     */
    constexpr unsigned char bitpos() const { return stash[3]; }
    /**
     * @ingroup stash-alias
     * @return Bit length of the current unaligned integer.
     */
    unsigned char& bitlen() noexcept { return stash[4]; }
    /**
     * @ingroup stash-alias
     * @return Bit length of the current unaligned integer.
     */
    constexpr unsigned char bitlen() const { return stash[4]; }
    /**
     * @ingroup stash-alias
     * @return Signed non-negative shift needed for predictions.
     */
    unsigned char& shift() noexcept { return stash[5]; }
    /**
     * @ingroup stash-alias
     * @return Signed non-negative shift needed for predictions.
     */
    constexpr unsigned char shift() const { return stash[5]; }
    /**
     * @ingroup stash-alias
     * @return Rice code prefix (Rice length as encoded in stream).
     */
    unsigned char& ricePrefix() noexcept { return stash[2]; }
    /**
     * @ingroup stash-alias
     * @return Rice code prefix (Rice length as encoded in stream).
     */
    constexpr unsigned char ricePrefix() const { return stash[2]; }
    /**
     * @ingroup stash-alias
     * @return Count of wasted less-significant bits in samples.
     */
    unsigned char& wasted() noexcept { return stash[1]; }
    /**
     * @ingroup stash-alias
     * @return Count of wasted less-significant bits in samples.
     */
    constexpr unsigned char wasted() const { return stash[1]; }
    /**
     * @ingroup stash-alias
     * @brief Rice code divider.
     */
    unsigned char& rice() noexcept { return stash[6]; }
    /**
     * @ingroup stash-alias
     * @brief Rice code divider.
     */
    constexpr unsigned char rice() const { return stash[6]; }
    /** @brief Subframe sample divider. */
    unsigned char& fence() noexcept { return stash[7]; }
    constexpr unsigned char fence() const { return stash[7]; }
    /**
     * @ingroup stash-alias
     * @return Rice code length.
     */
    unsigned char& ricelen() noexcept { return stash[8]; }
    /**
     * @ingroup stash-alias
     * @return Rice code length.
     */
    constexpr unsigned char ricelen() const { return stash[8]; }
    /**
     * @ingroup stash-alias
     * @return Residual substate.
     */
    unsigned char& ash() noexcept { return stash[9]; }
    /**
     * @ingroup stash-alias
     * @return Residual substate.
     */
    constexpr unsigned char ash() const { return stash[9]; }
    /**
     * @ingroup stash-alias
     * @return bit depth of warm-up samples
     */
    constexpr unsigned char warm_bits() const
    {
      return static_cast<unsigned char>(frame.sample_bits - wasted() + channel_is_side(frame.channels, channel_index));
    }
  };


  std::string_view channel_to_string(FrameChannels ch) noexcept;
}
