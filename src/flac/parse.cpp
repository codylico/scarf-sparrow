
#include "parse.hpp"
#include <vector>
#include <array>
#include <algorithm>
#include <utility>
#include <type_traits>
#include <limits>
#include <cstring>

namespace ScarfSparrow::Flac
{
  static constexpr std::array<unsigned char, 4> signature = {{0x66, 0x4C, 0x61, 0x43}};
  static constexpr unsigned streamInfoLength = 34;
  static constexpr unsigned seekPointLength = 18;
  static constexpr std::array<unsigned char, 8> sample_bits = {{255,8,12,0,16,20,24,32}};

  static constexpr std::array<std::array<int, 32>, 5> fixed_coeffs = {{
    {{0}},
    {{1}},
    {{2,-1}},
    {{3,-3,1}},
    {{4,-6,4,-1}},
  }};

#pragma region "ScarfSparrow/Flac/Parser / static"
  bool parser_framePrefixSanitize(FrameInfo const& info) noexcept
  {
    if (info.block_size == 0 || info.hz >= 15u)
      return false;
    if (info.channels >= FrameChannels::MAX)
      return false;
    if (info.sample_bits == 3u)
      return false;
    return true;
  }
  static std::size_t parser_sync_scan(Parser& parser, unsigned char const* ptr, std::size_t len) noexcept
  {
    auto& sync_check = parser.sync_check;
    for (std::size_t i = 0; i < len; ++i)
    {
      std::memmove(sync_check.data(), &sync_check[1], 3);
      sync_check[3] = ptr[i];
      if (sync_check[0] != 0xFF || (sync_check[1]&0xFE) != 0xF8 || (sync_check[3]&1u))
        continue;
      FrameInfo info;
      info.block_size = (sync_check[2]>>4);
      info.hz = (sync_check[2]&15u);
      info.channels = static_cast<FrameChannels>(sync_check[3]>>4);
      info.sample_bits = ((sync_check[3]>>1)&7u);
      if (!parser_framePrefixSanitize(info))
        continue;
      info.fullpos = parser.fullpos + i - 3;
      parser.state = State::Coded;
      parser.frame = info;
      if (parser.first_frame == std::numeric_limits<std::size_t>::max())
        parser.first_frame = info.fullpos;
      return i+1;
    }
    return len;
  }

  void parser_codedPrefix(Parser& parser, unsigned char ch)
  {
    if (ch < 0x80)
    {
      parser.length = 1;
      parser.frame.coded = ch;
    }
    else if (ch < 0xC0)
      parser.trap();
    else if (ch < 0xE0)
    {
      parser.length = 2;
      parser.frame.coded = (ch&0x1F);
    }
    else if (ch < 0xF0)
    {
      parser.length = 3;
      parser.frame.coded = (ch&0xF);
    }
    else if (ch < 0xF8)
    {
      parser.length = 4;
      parser.frame.coded = (ch&0x7);
    }
    else if (ch < 0xFC)
    {
      parser.length = 5;
      parser.frame.coded = (ch&0x3);
    }
    else if (ch < 0xFE)
    {
      parser.length = 6;
      parser.frame.coded = (ch&0x1);
    }
    else if (ch < 0xFF)
    {
      parser.length = 7;
      parser.frame.coded = 0;
    }
    else
      parser.trap();
    return;
  }
  bool parser_decodeBlockSize(Parser& parser)
  {
    switch (parser.frame.block_size & 15u)
    {
    case 0:
      parser.trap();
      return true;
    case 1:
      parser.frame.block_size = 192;
      return true;
    case 2:
    case 3:
    case 4:
    case 5:
      parser.frame.block_size = (144u << parser.frame.block_size);
      return true;
    case 6:
    case 7:
      parser.length = parser.frame.block_size - 5;
      parser.pos = 0;
      parser.frame.block_size = 0;
      return false;
    default:
      parser.frame.block_size = (1u << parser.frame.block_size);
      return true;
    }
  }
  bool parser_decodeHz(Parser& parser)
  {
    switch (parser.frame.hz & 15u)
    {
    case 0:
      parser.frame.hz = parser.info.hz;
      return true;
    case 1:
    case 2:
      parser.frame.hz = (44100u << parser.frame.hz);
      return true;
    case 3:
      parser.frame.hz = 192000u;
      return true;
    case 4:
    case 5:
      parser.frame.hz = (parser.frame.hz - 3) * 8000u;
      return true;
    case 6:
      parser.frame.hz = 22050u;
      return true;
    case 7:
    case 8:
      parser.frame.hz = (parser.frame.hz - 4) * 8000u;
      return true;
    case 9:
      parser.frame.hz = 44100u;
      return true;
    case 10:
    case 11:
      parser.frame.hz = 48000u << (parser.frame.hz - 10);
      return true;
    case 12:
    case 13:
    case 14:
      parser.pos = 0;
      parser.length = (parser.frame.hz >= 13 ? 2 : 1);
      return false;
    default:
      parser.trap();
      return true;
    }
  }
  void parser_postCoded(Parser& parser)
  {
    switch (parser.state)
    {
    case State::Coded:
      if (!parser_decodeBlockSize(parser))
      {
        parser.state = State::BlockSize;
        break;
      }
      [[fallthrough]];
    case State::BlockSize:
      if (!parser_decodeHz(parser))
      {
        parser.state = (parser.frame.hz == 14 ? State::TenHertz : State::Hertz);
        break;
      }
      [[fallthrough]];
    case State::Hertz:
    case State::TenHertz:
      if (parser.frame.sample_bits == 0)
        parser.frame.sample_bits = parser.info.sample_bits;
      else
        parser.frame.sample_bits = sample_bits[parser.frame.sample_bits&7u];
      parser.state = State::PrefixChecksum;
      break;
    default:
      parser.trap();
      break;
    }
  }
  void parser_frameUncommon(Parser& parser)
  {
    switch (parser.state)
    {
    case State::BlockSize:
      if (parser.frame.block_size >= 65535)
      {
        parser.trap();
        return;
      }
      parser.frame.block_size += 1;
      break;
    case State::Hertz:
      if (parser.length == 1)
        parser.frame.hz *= 1000u;
      break;
    case State::TenHertz:
      parser.frame.hz *= 10u;
      break;
    default:
      parser.trap();
      return;
    }
    parser_postCoded(parser);
  }

  static void parser_subframeLaunch(Parser& parser)
  {
    auto const header = parser.stash.front();
    if (parser.wasted() >= parser.frame.sample_bits)
    {
      // RFC-9639, section 9.2.2
      parser.trap();
      return;
    }
    parser.reserve();
    parser.coeffs = {};
    parser.past = {};
    if (header >= 32)
    {
      parser.state = State::LinearWarmup;
      parser.length = header-31;
    }
    else if (header >= 8 && header-8 < fixed_coeffs.size())
    {
      parser.state =
        (header == 8 ? State::ResiduePrefix : State::FixedWarmup);
      parser.coeffs = fixed_coeffs[header-8];
      parser.length = header-8;
    }
    else if (header == 0)
    {
      parser.state = State::Const;
      parser.length = 1;
    }
    else if (header == 1)
    {
      parser.state = State::Verbatim;
      parser.length = parser.frame.block_size;
    }
    else
      parser.trap();
    parser.pos = 0;
    parser.bitpos() = 0;
    parser.bitlen() = parser.warm_bits();
  }
  void parser_resolveSides(Parser& parser)
  {
    auto& raw_left = parser.stage[0];
    auto& raw_right = parser.stage[1];
    switch (parser.frame.channels)
    {
    case FrameChannels::MidSide:
      for (std::size_t i = 0; i < raw_left.size(); ++i)
      {
        int const mid = static_cast<int>((raw_left[i] << 1) | (raw_right[i]&1u));
        int const side = static_cast<int>(raw_right[i]);
        raw_left[i] = static_cast<SampleU32>((mid+side) / 2);
        raw_right[i] = static_cast<SampleU32>((mid-side) / 2);
      }
      break;
    case FrameChannels::LeftSide:
      for (std::size_t i = 0; i < raw_left.size(); ++i)
        raw_right[i] = raw_left[i] - raw_right[i];
      break;
    case FrameChannels::SideRight:
      for (std::size_t i = 0; i < raw_left.size(); ++i)
        raw_left[i] += raw_right[i];
      break;
    default:
      break;
    }
    for (auto& platform : parser.stage)
    {
      for (auto& sample : platform)
        sample = parser.frame.extend(sample);
    }
  }

  State parser_postToSink(Parser& parser)
  {
    parser.channel_index += 1;
    if (parser.channel_index < channel_count(parser.frame.channels))
    {
      parser.state = State::Subframe_Line;
      return State::Subframe_Line;
    }
    parser.state = State::SubframeEnding;
    parser.pos = 0;
    if (!parser.sink_ptr)
    {
      parser.sample_pos += parser.stage[0].size();
      return parser.trap();
    }
    // Resolve Sides.
    parser_resolveSides(parser);
    // Ship to sink.
    auto& sink = *parser.sink_ptr;
    for (unsigned i = 0; i < parser.channel_index; ++i)
    {
      sink.take(parser.stage[i].data(), parser.stage[i].size(), parser.sample_pos, i);
    }
    parser.sample_pos += parser.stage[0].size();
    return State::SubframeEnding;
  }

  void parser_residue(Parser& parser, std::vector<SampleU32>& channel, unsigned bit)
  {
    switch (parser.pos)
    {
    case 0:
      channel.emplace_back(0);
      parser.pos = 1;
      [[fallthrough]];
    case 1:
      if (!bit)
      {
        channel.back() += 1;
        return;
      }
      else
      {
        parser.pos = 2;
        if (parser.rice() > 0)
          return;
      }
      break;
    default:
      channel.back() = (channel.back() << 1) | bit;
      parser.bitpos() += 1;
      if (parser.bitpos() < parser.rice())
        return;
    }
    // Decode.
    SampleU32 const folded = channel.back();
    parser.log("Residue", folded);
    SampleU32 const sign = folded & 1u;
    int const unfolded = static_cast<int>(sign ? ~(folded >> 1u) : (folded >> 1u));
    int sample = 0;
    // Apply to coefficients.
    for (std::size_t i = 0; i < parser.coeffs.size(); ++i)
      sample += parser.coeffs[i] * parser.past[i];
    auto const negator = (sample < 0 ? ~(~0u>>parser.shift()) : 0);
    auto const prediction = (static_cast<SampleU32>(sample) >> parser.shift()) | negator;
    auto const corrected = prediction + unfolded;
    channel.back() = corrected;
    parser.record(static_cast<int>(corrected));
    // Reset states.
    parser.pos = 0;
    parser.bitpos() = 0;
    if (channel.size() >= parser.frame.block_size)
      parser_postToSink(parser);
    else if (channel.size() % parser.length == 0)
    {
      parser.state = State::ResidueParameter;
      parser.rice() = 0;
    }
    return;
  }

  template <typename t>
  static constexpr t parser_signext(t const& value, unsigned bits)
  {
    using Unsigned = std::make_unsigned_t<t>;
    if (bits == 0)
      return value ? static_cast<t>(-1) : 0;
    if (static_cast<Unsigned>(value) >> (bits-1))
      return static_cast<t>(value | ((~0u) << bits));
    return value;
  }

  State parser_fromVerbatim(Parser& parser)
  {
    auto& channel = parser.stage[parser.channel_index];
    switch (parser.state)
    {
    case State::FixedWarmup:
    case State::LinearWarmup:
      return parser.state+1;
    case State::Verbatim:
      return parser_postToSink(parser);
    case State::Const:
      channel.resize(parser.frame.block_size);
      std::fill(channel.begin()+1, channel.end(), channel.front());
      return parser_postToSink(parser);
    default:
      return parser.trap();
    }
    // Fill out the samples.
    SampleU32 filler = channel.front();
    channel.resize(parser.frame.block_size);
    std::fill(channel.begin(), channel.end(), filler);
    return State::SubframeEnding;
  }

  static void parser_subframe(Parser& parser, unsigned bit)
  {
    if (parser.broken())
      return;
    auto& channel = parser.stage[parser.channel_index];
    switch (parser.state)
    {
    case State::Subframe_Line:
      if (bit)
        parser.trap();
      parser.pos = 0;
      parser.stash = {};
      parser.state = State::SubframeInfix;
      channel.clear();
      break;
    case State::SubframeInfix:
      parser.stash.front() = static_cast<unsigned char>((parser.stash.front() << 1) | bit);
      parser.pos += 1;
      if (parser.pos >= 6)
      {
        parser.pos = 0;
        parser.state = State::Wasted;
      }
      break;
    case State::Wasted:
      parser.pos += 1;
      if (parser.pos == 1 && bit)
        break;
      else if (parser.pos > 1)
      {
        parser.wasted() += 1;
        if (!bit)
          break;
      }
      parser_subframeLaunch(parser);
      break;
    case State::Const:
    case State::Verbatim:
    case State::LinearWarmup:
    case State::FixedWarmup:
      if (parser.bitpos() == 0)
        channel.emplace_back(0);
      channel.back() = (channel.back() << 1) | bit;
      parser.bitpos() += 1;
      if (parser.bitpos() >= parser.bitlen())
      {
        channel.back() = parser_signext(channel.back(), parser.bitlen());
        parser.log("LinearWarmup", static_cast<int>(channel.back()));
        parser.record(channel.back());
        parser.bitpos() = 0;
        parser.pos += 1;
        if (parser.pos >= parser.length)
        {
          parser.state = parser_fromVerbatim(parser);
          parser.bitlen() = 0;
          parser.pos = 0;
        }
      }
      break;
    case State::CoeffBits:
      parser.bitlen() = (parser.bitlen() << 1) | bit;
      parser.pos += 1;
      if (parser.pos >= 4)
      {
        parser.state = (parser.bitlen() >= 15 ? parser.trap() : State::RightShift);
        parser.bitlen() += 1;
        parser.pos = 0;
      }
      break;
    case State::RightShift:
      parser.shift() = static_cast<unsigned char>((parser.shift() << 1) | bit);
      parser.pos += 1;
      if (parser.pos >= 5)
      {
        parser.log("RightShift", parser.shift());
        parser.state = (parser.shift() >= 15 ? parser.trap() : State::Coefficients);
        parser.pos = 0;
        parser.bitpos() = 0;
      }
      break;
    case State::Coefficients:
      parser.coeffs[parser.pos] = static_cast<int>((parser.coeffs[parser.pos] << 1) | bit);
      parser.bitpos() += 1;
      if (parser.bitpos() >= parser.bitlen())
      {
        parser.coeffs[parser.pos] = parser_signext(parser.coeffs[parser.pos], parser.bitlen());
        parser.log("Coefficients", parser.coeffs[parser.pos]);
        parser.pos += 1;
        parser.bitpos() = 0;
      }
      if (parser.pos >= parser.length)
      {
        parser.state = State::ResiduePrefix;
        parser.pos = 0;
      }
      break;
    case State::ResiduePrefix:
      parser.ricePrefix() = static_cast<unsigned char>((parser.ricePrefix() << 1) | bit);
      parser.pos += 1;
      if (parser.pos >= 2)
      {
        parser.ricelen() = (parser.ricePrefix() + 4);
        parser.pos = 0;
        parser.rice() = 0;
        if (parser.ricelen() >= 6)
          parser.trap();
        parser.state = State::Fence;
      }
      break;
    case State::Fence:
      parser.fence() = static_cast<unsigned char>((parser.fence() << 1) | bit);
      parser.pos += 1;
      if (parser.pos >= 4)
      {
        parser.state = State::ResidueParameter;
        parser.length = std::max<unsigned>(parser.frame.block_size >> parser.fence(), 1u);
        parser.pos = 0;
      }
      break;
    case State::ResidueParameter:
      parser.rice() = static_cast<unsigned char>((parser.rice() << 1) | bit);
      parser.bitpos() += 1;
      if (parser.bitpos() >= parser.ricelen())
      {
        parser.log("ResidueParameter", parser.rice());
        parser.state = (parser.rice() == (1u<<parser.ricelen())-1u) ? State::Escape : State::Residue;
        parser.bitpos() = 0;
        parser.pos = 0;
      }
      break;
    case State::Residue:
      parser_residue(parser, channel, bit);
      break;
    case State::Escape:
      parser.trap();
      break;
    case State::SubframeEnding:
      if (bit)
        parser.trap();
      break;
    default:
      parser.trap();
      break;
    }
  }
  void parser_sync(Parser& parser, unsigned char const* ptr, std::size_t len)
  {
    if (parser.broken())
      return;
    std::size_t const start = (parser.state == State::Sync ? parser_sync_scan(parser, ptr, len) : 0);
    for (std::size_t i = start; i < len; ++i)
    {
      if (parser.broken())
        break;
      switch (parser.state)
      {
      case State::Coded:
        if (parser.pos == 0)
          parser_codedPrefix(parser, ptr[i]);
        else if ((ptr[i] & 0xC0) != 0x80)
          parser.state = State::Broken;
        else
          parser.frame.coded = (parser.frame.coded << 6) | (ptr[i] & 0x3F);
        parser.pos += 1;
        if (parser.pos >= parser.length)
          parser_postCoded(parser);
        break;
      case State::BlockSize:
        parser.frame.block_size = (ptr[i]) | (parser.frame.block_size<<8);
        parser.pos += 1;
        if (parser.pos >= parser.length)
          parser_frameUncommon(parser);
        break;
      case State::Hertz:
      case State::TenHertz:
        parser.frame.hz = (ptr[i]) | (parser.frame.hz<<8);
        parser.pos += 1;
        if (parser.pos >= parser.length)
          parser_frameUncommon(parser);
        break;
      case State::PrefixChecksum:
        // TODO: Check the sum (poly = x^8+x^2+x^1+x^0)
        if (parser.sink_ptr)
          parser.sink_ptr->frameInfo(parser.frame);
        parser.state = State::Subframe_Line;
        parser.channel_index = 0;
        break;
      case State::SubframeEnding:
        // TODO: Check the sum (poly = x^16+x^15+x^2+x^0)
        parser.pos += 1;
        if (parser.pos >= 2)
        {
          parser.state = State::Sync;
          parser.sync_check = {};
          parser.pos = 0;
        }
        break;
      default:
        if (parser.state >= State::Subframe_Line)
        {
          for (int j = 7; j >= 0; --j)
          {
            parser.fullbit = static_cast<unsigned char>(j);
            parser_subframe(parser, (ptr[i]>>j)&1u);
          }
        }
        else
          parser.trap();
        break;
      }
    }
  }

  State parse_stateByMetaTag(Parser& parser) noexcept
  {
    unsigned char const stash = parser.stash[0];
    unsigned const length = parser.length;
    switch (stash & 127u)
    {
    case 0:
      return (length == streamInfoLength ? State::StreamMeta : parser.trap());
    case 3:
      return State::SeekInfo;
    case 127:
      return parser.trap();
    default:
      return State::Padding;
    }
  }

  void parser_metastore(Parser& parser, unsigned char next)
  {
    if (parser.pos < 18)
      parser.stash[parser.pos] = next;
    else if (parser.pos < 18+parser.info.md5.size())
      parser.info.md5[parser.pos - 18] = next;
    parser.pos += 1;
  }

  State parser_sanitizeInfo(Parser& parser)
  {
    auto& info = parser.info;
    if (info.max_block < info.min_block || info.min_block < 16)
      return parser.trap();
    if (info.sample_bits < 4 || info.sample_bits > 32)
      return parser.trap();
    parser.pos = 0;
    parser.sync_check = {};
    if (parser.sink_ptr)
      parser.sink_ptr->streamInfo(parser.info);
    return parser.metalast ? State::Sync : State::MetaHeader;
  }

  unsigned parser_read24(unsigned char const* ptr) noexcept
  {
    return (ptr[0] << 16) | (ptr[1] << 8) | ptr[2];
  }

  unsigned long long parser_read64(unsigned char const* ptr) noexcept
  {
    return (static_cast<unsigned long long>(ptr[0]) << 56)
      | (static_cast<unsigned long long>(ptr[1]) << 48)
      | (static_cast<unsigned long long>(ptr[2]) << 40)
      | (static_cast<unsigned long long>(ptr[3]) << 32)
      | (static_cast<unsigned long>(ptr[4]) << 24)
      | (static_cast<unsigned long>(ptr[5]) << 16)
      | (static_cast<unsigned>(ptr[6]) << 8)
      | ptr[7];
  }
  State parser_seekstore(Parser& parser, unsigned char ch)
  {
    if (parser.pos == 0)
      parser.seeks.reserve(parser.length / seekPointLength);
    unsigned const subpos = parser.pos % seekPointLength;
    parser.stash[subpos] = ch;
    parser.pos += 1;
    if (subpos >= 17)
    {
      SeekPoint next;
      next.target = static_cast<std::size_t>(parser_read64(&parser.stash[0]));
      next.offset = parser_read64(&parser.stash[8]);
      next.frame_samples = (parser.stash[16] << 8) | parser.stash[17];
      parser.seeks.push_back(next);
    }
    if (parser.pos < parser.length)
      return State::SeekInfo;
    parser.pos = 0;
    parser.sync_check = {};
    return parser.metalast ? State::Sync : State::MetaHeader;
  }
#pragma endregion

#pragma region "ScarfSparrow/Flac/Sink / interface"
  void Sink::streamInfo(StreamInfo const& )
  {
  }
  void Sink::frameInfo(FrameInfo const& )
  {
  }
#pragma endregion

#pragma region "ScarfSparrow/Flac/Parser / namespace-local"
  bool parse(Parser& parser, unsigned char const* ptr, std::size_t len)
  {
    for (std::size_t i = 0; i < len; ++i)
    {
      auto const old_state = parser.state;
      switch (parser.state)
      {
      case State::None:
      case State::Signature:
        if (parser.pos < 4)
        {
          if (signature[parser.pos] != ptr[i])
          {
            parser.state = static_cast<State>(static_cast<unsigned>(parser.state)+2);
            parser_sync(parser, parser.stash.data(), parser.pos);
            parser_sync(parser, &ptr[i], 1);
            break;
          }
          parser.stash[parser.pos] = ptr[i];
          parser.pos += 1;
        }
        if (parser.pos >= signature.size())
        {
          parser.state = State::MetaHeader;
          parser.pos = 0;
        }
        break;
      case State::Broken:
        return false;
      case State::MetaHeader:
        if (parser.pos < 4)
        {
          parser.stash[parser.pos] = ptr[i];
          parser.pos += 1;
        }
        if (parser.pos >= 4)
        {
          parser.metalast = ((parser.stash[0] & 128u) != 0);
          parser.length = parser_read24(&parser.stash[1]);
          parser.pos = 0;
          parser.state = parse_stateByMetaTag(parser);
        }
        break;
      case State::StreamMeta:
        parser_metastore(parser, ptr[i]);
        if (parser.pos >= streamInfoLength)
        {
          auto& info = parser.info;
          info.min_block = static_cast<unsigned short>((parser.stash[0] << 8) | parser.stash[1]);
          info.max_block = static_cast<unsigned short>((parser.stash[2] << 8) | parser.stash[3]);
          info.min_frame = parser_read24(&parser.stash[4]);
          info.max_frame = parser_read24(&parser.stash[7]);
          info.hz = (parser.stash[10] << 12) | (parser.stash[11] << 4) | ((parser.stash[12] >> 4)&15u);
          info.channels = ((parser.stash[12]>>1) & 7u) + 1;
          info.sample_bits = 1u + (((parser.stash[12] &1u) << 4) | ((parser.stash[13] >> 4) & 15u));
          info.sample_total = (parser.stash[13]&15u);
          for (int j = 14; j < 18; ++j)
            info.sample_total = (info.sample_total << 8) | parser.stash[j];
          parser.state = parser_sanitizeInfo(parser);
        }
        break;
      case State::SeekInfo:
        parser.state = parser_seekstore(parser, ptr[i]);
        break;
      case State::Padding:
        parser.pos += 1;
        if (parser.pos >= parser.length)
        {
          parser.pos = 0;
          parser.sync_check = {};
          parser.state = (parser.metalast ? State::Sync : State::MetaHeader);
        }
        break;
      case State::Sync:
      default:
        parser_sync(parser, &ptr[i], 1);
        break;
      }
      parser.fullpos += 1;
      // Trip the latch.
      if (parser.frame_latch && parser.state == State::Sync && old_state != State::Sync)
      {
        parser.frame_latch = false;
        break;
      }
    }
    return parser.state != State::Broken;
  }
#pragma endregion
}
