
#include "../src/flac/parse.hpp"
#include "../src/flac/api.hpp"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <string>
#include <string_view>
#include <cstring>
#include <cstdlib>
#include <cstdlib>

namespace Flac = ScarfSparrow::Flac;

struct Arg
{
  Flac::TranscodeLog logger = {};
  unsigned pop_level = 0x3fFFffFF;
  void parse(int argc, char** argv, int& argi)
  {
    std::string_view key = argv[argi]+1;
    if (argi == argc-1)
    {
      ++argi;
      return;
    }
    if (key == "v")
    {
      char* endptr = nullptr;
      logger.fullstart = std::strtoul(argv[argi], &endptr, 0);
      if (!endptr || *endptr!='-')
        return;
      char const* const next = endptr+1;
      logger.fullstop = std::strtoul(next, nullptr, 0);
      logger.log_ptr = &std::cout;
    }
    else if (key == "p")
    {
      argi += 1;
      pop_level = static_cast<unsigned>(std::strtoul(argv[argi], nullptr, 0));
    }
  }
};

class TestSink : public Flac::Sink
{
public:
  std::size_t frame_index = 0;
  std::array<Flac::SampleU32,8> last_samples = {};
  std::size_t popcount = 0;
  Flac::SampleU32 pop_level = 0x3fFFffFF;
  void take(Flac::SampleU32 const* samples, std::size_t count, std::size_t , unsigned channel) override
  {
    auto& last_sample = last_samples[channel];
    for (std::size_t i = 0; i < count; ++i)
    {
      auto const current = samples[i];
      unsigned diff = (current - last_sample);
      if (diff & 0x80000000)
        diff = ~diff + 1u;
      if (diff >= pop_level)
      {
        popcount += 1;
      }
      last_sample = current;
    }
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

bool test_flac(std::string const& fn, Arg& arg)
{
  TestSink test_sink;
  Flac::Parser parser;
  parser.sink_ptr = &test_sink;
  parser.logger = arg.logger;
  test_sink.pop_level = arg.pop_level;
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
  }
  if (test_sink.popcount > 0)
    std::cout << "\tpopcount: " << test_sink.popcount << std::endl;
  in.close();
  return true;
}


int main(int argc, char **argv)
{
  bool ok = true;
  Arg arg;
  for (int argi = 1; argi < argc; ++argi)
  {
    if (argv[argi][0] == '-')
    {
      arg.parse(argc, argv, argi);
      continue;
    }
    ok &= test_flac(argv[argi], arg);
    arg = {};
  }
  return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
