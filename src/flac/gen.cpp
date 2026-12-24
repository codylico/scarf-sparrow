
#include "gen.hpp"
#include <algorithm>
#include <utility>
#include <cstring>

namespace ScarfSparrow::Flac {
  static constexpr std::array<unsigned char, 4> signature = {{0x66, 0x4C, 0x61, 0x43}};
  static constexpr std::array<unsigned char, 4> streamMetaPrefix = {{0,0,0,34}};
  static constexpr unsigned MaxPadding = 256*256*256-1;

#pragma region "ScarfSparrow/Flac/Source / interface"
  void Source::streamPrepare(StreamInfo& )
  {
  }
  void Source::framePrepare(FrameInfo& )
  {
  }
#pragma endregion

#pragma region "ScarfSparrow/Flac/Generator / static"
  static void gen_put16(unsigned char* ptr, unsigned n) noexcept
  {
    ptr[0] = static_cast<unsigned char>(n>>8);
    ptr[1] = static_cast<unsigned char>(n&255u);
  }
  static void gen_put24(unsigned char* ptr, unsigned n) noexcept
  {
    ptr[0] = static_cast<unsigned char>((n>>16)&255u);
    ptr[1] = static_cast<unsigned char>((n>>8)&255u);
    ptr[2] = static_cast<unsigned char>(n&255u);
  }
  static void gen_put32(unsigned char* ptr, std::size_t n) noexcept
  {
    ptr[0] = static_cast<unsigned char>((n>>24)&255u);
    ptr[1] = static_cast<unsigned char>((n>>16)&255u);
    ptr[2] = static_cast<unsigned char>((n>>8)&255u);
    ptr[3] = static_cast<unsigned char>(n&255u);
  }
  static void gen_put64(unsigned char* ptr, unsigned long long n) noexcept
  {
    ptr[0] = static_cast<unsigned char>((n>>56)&255u);
    ptr[1] = static_cast<unsigned char>((n>>48)&255u);
    ptr[2] = static_cast<unsigned char>((n>>40)&255u);
    ptr[3] = static_cast<unsigned char>((n>>32)&255u);
    ptr[4] = static_cast<unsigned char>((n>>24)&255u);
    ptr[5] = static_cast<unsigned char>((n>>16)&255u);
    ptr[6] = static_cast<unsigned char>((n>>8)&255u);
    ptr[7] = static_cast<unsigned char>(n&255u);
  }

  static State gen_validateStreamInfo(Generator& gen) noexcept
  {
    auto const& info = gen.info;
    if (info.min_block > info.max_block)
      return gen.trap();
    if (info.min_frame > info.max_frame || info.max_frame >= 256*65536)
      return gen.trap();
    if (info.channels > 8)
      return gen.trap();
    if (info.sample_bits > 32 || info.sample_bits == 0)
      return gen.trap();
    return State::StreamMeta;
  }
#pragma endregion

#pragma region "ScarfSparrow/Flac/Generator / namespace-local"
  std::size_t generate(Generator& gen, unsigned char* ptr, std::size_t len)
  {
    if (gen.broken() || gen.last)
      return 0;
    for (std::size_t i = 0; i < len; ++i)
    {
      auto const old_state = gen.state;
      switch (gen.state)
      {
      case State::None:
      case State::Signature:
        ptr[i] = signature[gen.pos];
        gen.pos += 1;
        if (gen.pos >= signature.size())
        {
          gen.state = State::StreamMeta;
          gen.pos = 0;
        }
        break;
      case State::StreamMeta:
        if (gen.pos == 0)
        {
          if (gen.src_ptr)
            gen.src_ptr->streamPrepare(gen.info);
          gen_validateStreamInfo(gen);
          ptr[i] = (gen.seeks.empty() && gen.meta_padding == 0 ? 128 : 0);
          gen.stash = {};
          gen_put16(&gen.stash[0], gen.info.min_block);
          gen_put16(&gen.stash[2], gen.info.max_block);
          gen_put24(&gen.stash[4], gen.info.min_frame);
          gen_put24(&gen.stash[7], gen.info.max_frame);
          auto const bits_m1 = gen.info.sample_bits-1;
          gen.stash[10] = static_cast<unsigned char>((gen.info.hz >> 12)&255u);
          gen.stash[11] = static_cast<unsigned char>((gen.info.hz >> 4)&255u);
          gen.stash[12] = static_cast<unsigned char>(((gen.info.hz << 4)&255u)
            | ((gen.info.channels-1)<<1) | (bits_m1>>4));
          gen.stash[13] = static_cast<unsigned char>((bits_m1<<4) | (gen.info.sample_total >> 32));
          gen_put32(&gen.stash[14], gen.info.sample_total);
        }
        else if (gen.pos < 4)
          ptr[i] = (34u >> ((3 - gen.pos)*8));
        else if (gen.pos < 22)
          ptr[i] = gen.stash[gen.pos-4];
        else
          ptr[i] = gen.info.md5[gen.pos - 22];
        gen.pos += 1;
        if (gen.pos >= 38)
        {
          gen.state = (gen.seeks.empty() && gen.meta_padding == 0 ? State::Sync : State::SeekInfo);
          gen.pos = 0;
        }
        break;
      case State::SeekInfo:
        if (gen.pos == 0)
        {
          gen.length = static_cast<unsigned>(gen.seeks.size() * 18) + 4;
          ptr[i] = (gen.meta_padding ? 3 : 131);
        }
        else if (gen.pos < 4)
          ptr[i] = static_cast<unsigned char>((gen.length - 4) >> ((3 - gen.pos)*8));
        else
        {
          unsigned const subpos = (gen.pos-4) % 18;
          if (subpos == 0)
          {
            auto const& seek = gen.seeks[(gen.pos-4) / 18];
            gen_put64(&gen.stash[0], seek.target);
            gen_put64(&gen.stash[8], seek.offset);
            gen_put16(&gen.stash[16], seek.frame_samples);
          }
          ptr[i] = gen.stash[subpos];
        }
        gen.pos += 1;
        if (gen.pos >= gen.length)
        {
          gen.pos = 0;
          gen.state = (gen.meta_padding > 0 ? State::MetaHeader : State::Sync);
        }
        break;
      case State::MetaHeader:
        if (gen.pos == 0)
        {
          ptr[i] = 129; // this generator puts padding at the end
          gen.length = std::min<unsigned>(static_cast<unsigned>(gen.meta_padding), MaxPadding);
        }
        else if (gen.pos < 4)
          ptr[i] = static_cast<unsigned char>(gen.length >> ((3 - gen.pos)*8));
        else if (gen.pos-4 < gen.length)
          ptr[i] = 0;
        gen.pos += 1;
        if (gen.pos >= 4 && gen.pos - 4 >= gen.length)
          gen.state = State::Sync;
        break;
      case State::Broken:
        return 0;
      default:
        return i;
      }
      gen.fullpos += 1;
      // Trip the latch.
      if (gen.frame_latch && gen.state == State::Sync && old_state != State::Sync)
      {
        gen.frame_latch = false;
        return i+1;
      }
    }
    return len;
  }
#pragma endregion
}
