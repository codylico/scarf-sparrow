
#include "api.hpp"
#include <sstream>
#include <string>
#include <algorithm>
#include <iomanip>
#include <cassert>

namespace ScarfSparrow::Flac
{
  struct Factor32
  {
    SampleU32 factor;
    unsigned short param;
  };
  static constexpr std::array<Factor32, 33> factor32_list = {{
    {1,0},
    {0xFFffFFff, 0},
    {1431655765, 0},
    {613566756, 1},
    {286331153, 0},
    {138547332, 5},
    {68174084, 4},
    {33818640, 3},
    {16843009, 0},
    {8405024, 4},
    {4198404, 8},
    {2098176, 1},
    {1048832, 4},
    {524352, 7},
    {262160, 10},
    {131076, 13},
    {65537, 0},
    {32768, 2},
    {16384, 4},
    {8192, 6},
    {4096, 8},
    {2048, 10},
    {1024, 12},
    {512, 14},
    {256, 16},
    {128, 18},
    {64, 20},
    {32, 22},
    {16, 24},
    {8, 26},
    {4, 28},
    {2, 30},
    {1, 0},
  }};

  static constexpr Factor32 factor32_item(unsigned i)
  {
    return i < factor32_list.size() ? factor32_list[i] : factor32_list.front();
  }

  std::string StreamInfo::md5_string() const
  {
    std::ostringstream out;
    out << std::hex << std::setw(2) << std::setfill('0');
    for (unsigned char ch : md5)
    {
      out << static_cast<unsigned>(ch);
    }
    return out.str();
  }

  std::string_view channel_to_string(FrameChannels ch) noexcept
  {
    switch (ch)
    {
    case FrameChannels::Mono: return "Mono";
    case FrameChannels::Stereo: return "Stereo";
    case FrameChannels::Three: return "Three";
    case FrameChannels::Four: return "Four";
    case FrameChannels::Five: return "Five";
    case FrameChannels::Six: return "Six";
    case FrameChannels::Seven: return "Seven";
    case FrameChannels::Eight: return "Eight";
    case FrameChannels::MidSide: return "MidSide";
    case FrameChannels::LeftSide: return "LeftSide";
    case FrameChannels::SideRight: return "SideRight";
    default: return {};
    }
  }

#pragma region "ScarfSparrow/Flac/Transcoder / methods"
  SampleU32 FrameInfo::extend(SampleU32 u32) const noexcept
  {
    return frame_extend(u32, sample_bits);
  }
  SampleU32 frame_extend(SampleU32 u32, int sample_bits) noexcept
  {
    auto const item = factor32_item(sample_bits);
    auto const cut = (~(~0u << sample_bits) & u32);
    return cut*item.factor | (cut >> item.param);
  }
  SampleU32 FrameInfo::shrink(SampleU32 u32) const noexcept
  {
    return (u32>>(32-sample_bits)) | ((u32&0x80000000)?~(~0u>>(32-sample_bits)):0u);
  }
#pragma endregion

#pragma region "ScarfSparrow/Flac/Transcoder / methods"
  void Transcoder::cycleSyncSum(unsigned char ch) noexcept
  {
    unsigned sync_tmp = sync_crc;
    for (int i = 0; i < 8; ++i)
    {
      unsigned next = sync_tmp<<1;
      if ((sync_tmp ^ (ch<<i))&128u)
        next = next^7; // x^2 + x^1 + x^0
      sync_tmp = next;
    }
    sync_crc = static_cast<unsigned char>(sync_tmp);
    cycleFootSum(ch);
  }

  void Transcoder::cycleFootSum(unsigned char ch) noexcept
  {
    unsigned foot_tmp = foot_crc;
    for (int i = 0; i < 8; ++i)
    {
      unsigned next = foot_tmp<<1;
      if (((foot_tmp>>8) ^ (ch<<i))&128u)
        next = next^0x8005; // x^15 + x^2 + x^0
      foot_tmp = next;
    }
    foot_crc = static_cast<unsigned short>(foot_tmp);
  }

  void Transcoder::reserve()
  {
    for (auto& v : stage)
      v.reserve(65535);
  }

  void Transcoder::record(int past_sample) noexcept
  {
    std::copy_backward(past.begin(), past.end()-1, past.end());
    past.front() = past_sample;
  }

  void Transcoder::log(std::string_view key, int value)
  {
    return logger.log(fullpos, fullbit, key, value);
  }
  void Transcoder::log(std::string_view key, SampleU32 value)
  {
    return logger.log(fullpos, fullbit, key, static_cast<int>(value));
  }
#pragma endregion

#pragma region "ScarfSparrow/Flac/Log / methods"
  void TranscodeLog::log(std::size_t fullpos, unsigned char fullbit, std::string_view key, int value)
  {
    if (fullpos < fullstart || fullstop <= fullpos || !log_ptr)
      return;
    (*log_ptr) << "[log "<<fullpos<<','<<static_cast<int>(fullbit)<<" "<<key<<" = "<<value<<"]\n";
  }
#pragma endregion
}
