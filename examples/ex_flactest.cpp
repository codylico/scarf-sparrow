
#include "../src/flac/parse.hpp"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <string>
#include <cstring>
#include <cstdlib>

namespace Flac = ScarfSparrow::Flac;

class TestSink : public Flac::Sink
{
public:
  std::size_t frame_index = 0;
  void take(Flac::SampleU32 const* , std::size_t , std::size_t , unsigned ) override
  {
  }
  void streamInfo(Flac::StreamInfo const& info) override
  {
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
  }
  void frameInfo(Flac::FrameInfo const& frame) override
  {
    std::cout << "\tframe["<<frame_index<<"]:" << std::endl;
    frame_index += 1;
    std::cout << "\t\tfullpos: " << std::hex << std::showbase << frame.fullpos << std::endl;
    std::cout << "\t\tblock_size: " << std::dec << frame.block_size << std::endl;
    std::cout << "\t\thz: " << frame.hz << std::endl;
    std::cout << "\t\tchannels: " << channel_to_string(frame.channels) << std::endl;
    std::cout << "\t\tsample_bits: " << static_cast<unsigned>(frame.sample_bits) << std::endl;
    std::cout << "\t\tcoded: " << frame.coded << std::endl;
  }
};

bool test_flac(std::string const& fn)
{
  TestSink test_sink;
  Flac::Parser parser;
  parser.sink_ptr = &test_sink;
  std::ifstream in(fn, std::ios_base::binary);
  std::cout << fn << std::endl;
  while (in)
  {
    std::array<char,2048> buf = {};
    in.read(buf.data(), buf.size());
    std::streamsize const len = in.gcount();
    std::array<unsigned char, 2048> ubuf = {};
    std::memcpy(ubuf.data(), buf.data(), static_cast<std::size_t>(len));
    bool const ok = Flac::parse(parser, ubuf.data(), static_cast<std::size_t>(len));
    if (!ok)
      return false;
    if (parser.state >= Flac::State::SubframeInfix)
      break;
  }
  in.close();
}

int main(int argc, char **argv)
{
  bool ok = true;
  for (int argi = 1; argi < argc; ++argi)
  {
    ok &= test_flac(argv[argi]);
  }
  return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
