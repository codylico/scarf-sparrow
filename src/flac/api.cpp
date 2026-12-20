
#include "api.hpp"
#include <sstream>
#include <string>
#include <iomanip>

namespace ScarfSparrow::Flac
{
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
}
