
#include "../src/flac/parse.hpp"
#include <iostream>
#include <fstream>
#include <string>
#include <cstring>
#include <cstdlib>

namespace Flac = ScarfSparrow::Flac;

bool get_flac_info(std::string const& fn)
{
  Flac::Parser parser;
  std::ifstream in(fn, std::ios_base::binary);
  while (in)
  {
    std::array<char,256> buf = {};
    in.read(buf.data(), buf.size());
    std::streamsize const len = in.gcount();
    std::array<unsigned char, 256> ubuf = {};
    std::memcpy(ubuf.data(), buf.data(), static_cast<std::size_t>(len));
    bool const ok = Flac::parse(parser, ubuf.data(), static_cast<std::size_t>(len));
    if (!ok)
      return false;
    if (parser.state == Flac::State::Sync
    ||  parser.state >= Flac::State::Data_Line)
    {
      break;
    }
  }
  in.close();
  auto& info = parser.info;
  std::cout << fn << std::endl;
  std::cout << "\tmin_block: " << info.min_block << std::endl;
  std::cout << "\tmax_block: " << info.max_block << std::endl;
  std::cout << "\tmin_frame: " << info.min_frame << std::endl;
  std::cout << "\tmax_frame: " << info.max_frame << std::endl;
  std::cout << "\thz: " << info.hz << std::endl;
  std::cout << "\tchannels: " << static_cast<unsigned>(info.channels) << std::endl;
  std::cout << "\tsample_bits: " << static_cast<unsigned>(info.sample_bits) << std::endl;
  std::cout << "\tsample_total: " << info.sample_total << std::endl;
  if (info.hz > 0 && info.sample_total > 0)
    std::cout << "\tseconds: " << info.sample_total / static_cast<double>(info.hz) << std::endl;
  std::cout << "\tmd5: " << info.md5_string() << std::endl;
  constexpr auto Empty = static_cast<std::size_t>(-1);
  for (auto const& point : parser.seeks)
  {
    if (point.target == Empty)
      std::cout << "\tseek ~" << std::endl;
    else
      std::cout << "\tseek " << point.target << " ~> " << point.offset << " (" << point.frame_samples << ")" << std::endl;
  }
  return true;
}

int main(int argc, char **argv)
{
  bool ok = true;
  for (int argi = 1; argi < argc; ++argi)
  {
    ok &= get_flac_info(argv[argi]);
  }
  return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
