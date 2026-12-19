
#include "parse.hpp"

namespace ScarfSparrow::Flac
{
  static constexpr std::array<unsigned char, 4> signature = {{0x66, 0x4C, 0x61, 0x43}};
  static constexpr unsigned streamInfoLength = 34;
  static constexpr unsigned seekPointLength = 18;

#pragma region "ScarfSparrow/Flac/Parser / namespace-local"
  void parser_sync(Parser& parser, unsigned char const* ptr, std::size_t len)
  {
    if (parser.state == State::Broken)
      return;
  }

  State parse_stateByMetaTag(unsigned char stash, unsigned length) noexcept
  {
    switch (stash & 127u)
    {
    case 0:
      return (length == streamInfoLength ? State::StreamMeta : State::Broken);
    case 3:
      return State::SeekInfo;
    case 127:
      return State::Broken;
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
      return State::Broken;
    if (info.sample_bits < 4 || info.sample_bits > 32)
      return State::Broken;
    parser.pos = 0;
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
      next.increment = (parser.stash[16] << 8) | parser.stash[17];
      parser.seeks.push_back(next);
    }
    if (parser.pos < parser.length)
      return State::SeekInfo;
    parser.pos = 0;
    return parser.metalast ? State::Sync : State::MetaHeader;
  }
#pragma endregion

#pragma region "ScarfSparrow/Flac/Parser / namespace-local"
  bool parse(Parser& parser, unsigned char const* ptr, std::size_t len)
  {
    for (std::size_t i = 0; i < len; ++i)
    {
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
          parser.state = parse_stateByMetaTag(parser.stash[0], parser.length);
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
          parser.state = (parser.metalast ? State::Sync : State::MetaHeader);
        }
        break;
      case State::Sync:
      default:
        parser_sync(parser, &ptr[i], 1);
        break;
      }
      parser.fullpos += 1;
    }
    return parser.state != State::Broken;
  }
#pragma endregion
}
