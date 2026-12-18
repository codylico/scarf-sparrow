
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
}
