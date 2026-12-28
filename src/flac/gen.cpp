
#include "gen.hpp"
#include <array>
#include <algorithm>
#include <utility>
#include <limits>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cassert>

#if (defined __cpp_lib_bitops)
#  include <bit>
#endif //__cpp_lib_bitops

namespace ScarfSparrow::Flac {
  static constexpr std::array<unsigned char, 4> signature = {{0x66, 0x4C, 0x61, 0x43}};
  static constexpr std::array<unsigned char, 4> streamMetaPrefix = {{0,0,0,34}};
  static constexpr unsigned MaxPadding = 256*256*256-1;

  static constexpr std::array<unsigned char, 41> emptyComment = {{
    4,0,0,37,
    29,0,0,0,
    'S','c','a','r','f','S','p','a',
    'r','r','o','w',' ','b','u','i',
    'l','t','i','n',' ','F','L','A',
    'C',' ','0','.','3',
    0,0,0,0
  }};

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

  static unsigned generate_sizeBits(unsigned short block_size)
  {
    switch (block_size)
    {
    case 192: return 1;
    case 256: return 8;
    case 512: return 9;
    case 576: return 2;
    case 1024: return 10;
    case 1152: return 3;
    case 2048: return 11;
    case 2304: return 4;
    case 4096: return 12;
    case 4608: return 5;
    case 8192: return 13;
    case 16384: return 14;
    case 32768: return 15;
    default:
      return (block_size <= 255) ? 6 : 7;
    }
  }

  static unsigned generate_hzBits(unsigned hz)
  {
    switch (hz)
    {
    case 8000: return 4;
    case 16000: return 5;
    case 22050: return 6;
    case 24000: return 7;
    case 32000: return 8;
    case 44100: return 9;
    case 48000: return 10;
    case 88200: return 1;
    case 96000: return 11;
    case 176400: return 2;
    case 192000: return 3;
    default:
      if (hz % 1000 == 0 && hz <= 255000)
        return 12;
      else if (hz <= 65535)
        return 13;
      else if (hz % 10 == 0 && hz <= 655350)
        return 14;
      else
        return 0;
    }
  }
  static unsigned generate_sampleBits(unsigned char sample_bits)
  {
    switch (sample_bits)
    {
    case 8: return 1;
    case 12: return 2;
    case 16: return 4;
    case 20: return 5;
    case 24: return 6;
    case 32: return 7;
    default: return 0;
    }
  }

  static constexpr int gen_toUtf8Length(int bitcount)
  {
    return (bitcount+3) / 5;
  }
  static int gen_measureUtf8(std::size_t num) noexcept
  {
#if (defined __cpp_lib_bitops)
    return gen_toUtf8Length(std::numeric_limits<std::size_t>::digits - std::countl_zero(num));
#else
    int count = 0;
    for (std::size_t i = 0; i < std::numeric_limits<std::size_t>::digits; ++i)
    {
      if (!num)
        return gen_toUtf8Length(count);
      num >>= 1;
      count += 1;
    }
    return gen_toUtf8Length(count);
#endif //__cpp_lib_bitops
  }

  static int gen_measureCoeff(int coeff) noexcept
  {
    unsigned num = static_cast<unsigned>(std::abs(-coeff));
#if (defined __cpp_lib_bitops)
    return 1+std::numeric_limits<std::size_t>::digits - std::countl_zero(num);
#else
    int count = 0;
    for (std::size_t i = 0; i < std::numeric_limits<std::size_t>::digits; ++i)
    {
      if (!num)
        return 1+count;
      num >>= 1;
      count += 1;
    }
    return 1+count;
#endif //__cpp_lib_bitops
  }

  static unsigned gen_measureResidual(unsigned x) noexcept
  {
    unsigned num = x;
#if (defined __cpp_lib_bitops)
    return std::numeric_limits<std::size_t>::digits - std::countl_zero(num);
#else
    int count = 0;
    for (std::size_t i = 0; i < std::numeric_limits<std::size_t>::digits; ++i)
    {
      if (!num)
        return 1+count;
      num >>= 1;
      count += 1;
    }
    return count;
#endif //__cpp_lib_bitops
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

  bool generate_sync_prepare(Generator& gen)
  {
    gen.sync_crc = 0;
    gen.foot_crc = 0;
    if (!gen.src_ptr)
    {
      gen.last = true;
      return false;
    }
    gen.frame = {};
    gen.src_ptr->framePrepare(gen.frame);
    if (gen.frame.block_size == 0)
    {
      gen.last = true;
      return false;
    }
    if (gen.frame.channels < FrameChannels::MAX
    &&  channel_count(gen.frame.channels) != gen.info.channels)
    {
      gen.trap();
      return false;
    }
    else if (gen.frame.channels >= FrameChannels::MAX)
      gen.frame.channels = static_cast<FrameChannels>(gen.info.channels-1);
    if (gen.frame.hz != 0 && gen.info.hz != gen.frame.hz)
    {
      gen.trap();
      return false;
    }
    else if (gen.frame.hz == 0)
      gen.frame.hz = gen.info.hz;
    if (gen.frame.sample_bits != 0
    &&  (gen.info.sample_bits != gen.frame.sample_bits || gen.frame.sample_bits > 32))
    {
      gen.trap();
      return false;
    }
    else if (gen.frame.sample_bits == 0)
      gen.frame.sample_bits = gen.info.sample_bits;
    if (gen.frame.coded == 0)
    {
      // Auto-fill.
      if (gen.info.min_block == gen.info.max_block && gen.info.min_block > 0)
        gen.frame.coded = gen.sample_pos / gen.info.min_block;
      else
        gen.frame.coded = gen.sample_pos;
    }
    if (gen.first_frame == std::numeric_limits<std::size_t>::max())
      gen.first_frame = gen.fullpos;
    gen.stash[0] = 0xFF;
    gen.stash[1] = (gen.info.min_block == gen.info.max_block) ? 0xF8 : 0xF9;
    auto const size_bits = generate_sizeBits(gen.frame.block_size);
    auto const hz_bits = generate_hzBits(gen.frame.hz);
    gen.stash[2] = static_cast<unsigned char>((size_bits << 4) | (hz_bits));
    gen.stash[3] = static_cast<unsigned char>((static_cast<unsigned>(gen.frame.channels) << 4)
      | (generate_sampleBits(gen.frame.sample_bits) << 1));
    return true;
  }



  State generate_coded(Generator& gen) noexcept
  {
    auto const coded = gen.frame.coded;
    if (coded <= 0x7F)
    {
      gen.stash[0] = static_cast<unsigned char>(coded);
      gen.length = 1;
      return State::Coded;
    }
    int const continues = gen_measureUtf8(coded);
    if (continues > 7)
      return gen.trap();
    for (int j = 0; j < continues; ++j)
    {
      auto const shift = ((continues-j-1)*6) & 31;
      gen.stash[j] = static_cast<unsigned char>(coded >> shift);
      if (j == 0)
        gen.stash[j] = ((gen.stash[j] & (0x7f >> continues)) | ~(0xff >> continues));
      else
        gen.stash[j] = ((gen.stash[j] & 0x3f) | 0x80);
    }
    gen.length = static_cast<unsigned>(continues);
    return State::Coded;
  }
  void generate_postCoded(Generator& gen)
  {
    switch (gen.state)
    {
    case State::Coded:
      if (auto const size_bits = generate_sizeBits(gen.frame.block_size); (size_bits & 14u) == 6u)
      {
        gen.state = State::BlockSize;
        gen_put16(&gen.stash[0], gen.frame.block_size-1);
        gen.pos = (size_bits == 6 ? 1 : 0);
        return;
      }
      [[fallthrough]];
    case State::BlockSize:
      if (auto const hz_bits = generate_hzBits(gen.frame.hz); (hz_bits & 12u) == 12u)
      {
        gen.state = State::Hertz;
        if (hz_bits == 14)
        {
          gen.state = State::TenHertz;
          gen_put16(&gen.stash[0], gen.frame.hz/10);
          gen.pos = 0;
        }
        else if (hz_bits == 12)
        {
          gen.stash[1] = static_cast<unsigned char>(gen.frame.hz/1000);
          gen.pos = 1;
        }
        else
        {
          gen_put16(&gen.stash[0], static_cast<unsigned short>(gen.frame.hz));
          gen.pos = 0;
        }
        return;
      }
      [[fallthrough]];
    default:
      gen.state = State::PrefixChecksum;
      break;
    }
  }
  void generate_resolveSides(Generator& gen)
  {
    for (auto& platform : gen.stage)
    {
      for (auto& sample : platform)
        sample = gen.frame.shrink(sample);
    }
    auto& raw_left = gen.stage[0];
    auto& raw_right = gen.stage[1];
    switch (gen.frame.channels)
    {
    case FrameChannels::MidSide:
      for (std::size_t i = 0; i < raw_left.size(); ++i)
      {
        int const left = static_cast<int>(raw_left[i]);
        int const right = static_cast<int>(raw_right[i]);
        // TODO: Decide if `left+(right-left)/2` is better.
        raw_left[i] = static_cast<SampleU32>((left+right) / 2);
        raw_right[i] = static_cast<SampleU32>(right-left);
      }
      break;
    case FrameChannels::LeftSide:
      for (std::size_t i = 0; i < raw_left.size(); ++i)
        raw_right[i] -= raw_left[i];
      break;
    case FrameChannels::SideRight:
      for (std::size_t i = 0; i < raw_left.size(); ++i)
        raw_left[i] = raw_right[i] - raw_left[i];
      break;
    default:
      break;
    }
  }

  static constexpr unsigned genMaxWarmup = 4;
  static constexpr unsigned genMatrixWarmup = genMaxWarmup*genMaxWarmup;
  static constexpr double genZeroLevel = 0.5;
  /** @brief Row-major matrix. */
  using GenMatrix = std::array<double, genMatrixWarmup>;
  void gen_swapRows(GenMatrix& mat, std::size_t r1, std::size_t r2) noexcept
  {
    assert(r1 < genMaxWarmup);
    assert(r2 < genMaxWarmup);
    auto const start1 = r1*genMaxWarmup;
    auto const start2 = r2*genMaxWarmup;
    for (std::size_t i = 0; i < genMaxWarmup; ++i)
      std::swap(mat[start1+i], mat[start2+i]);
  }
  void gen_subtractRow(GenMatrix& mat, std::size_t dst, std::size_t src, double factor) noexcept
  {
    assert(dst < genMaxWarmup);
    assert(src < genMaxWarmup);
    auto const dst_start = dst*genMaxWarmup;
    auto const src_start = src*genMaxWarmup;
    for (std::size_t i = 0; i < genMaxWarmup; ++i)
      mat[dst_start+i] -= factor*mat[src_start+i];
  }
  void gen_divideRow(GenMatrix& mat, std::size_t r, double factor) noexcept
  {
    assert(r < genMaxWarmup);
    auto const start = r*genMaxWarmup;
    for (std::size_t i = 0; i < genMaxWarmup; ++i)
      mat[start+i] /= factor;
  }
  /**
   * @brief Invert a matrix.
   * @param[out] out inverse on success
   * @param in matrix to invert
   * @return whether an inverse was found
   */
  bool gen_matinv(GenMatrix& out, GenMatrix const& in) noexcept
  {
    GenMatrix clobber = in;
    GenMatrix draft = {};
    // Prefill draft with identity.
    for (std::size_t j = 0; j < draft.size(); ++j)
      draft[j] = (j/genMaxWarmup == j%genMaxWarmup) ? 1.0 : 0.0;
    // Gauss-Siedel.
    for (std::size_t i = 0; i < genMaxWarmup; ++i)
    {
      // Find the biggest row.
      double anchor = std::fabs(clobber[i*genMaxWarmup + i]);
      std::size_t anchor_row = i;
      for (std::size_t k = i+1; k < genMaxWarmup; ++k)
      {
        double const candidate = std::fabs(clobber[k*genMaxWarmup + i]);
        if (!(candidate > anchor))
          continue;
        anchor = candidate;
        anchor_row = k;
      }
      if (!(anchor > std::numeric_limits<double>::epsilon()))
      {
        // Either guitar string (NaN) or close to zero; not invertible.
        return false;
      }
      gen_swapRows(draft, i, anchor_row);
      gen_swapRows(clobber, i, anchor_row);

      anchor = clobber[i*genMaxWarmup + i];
      // Cancel it out.
      for (std::size_t k = i+1; k < genMaxWarmup; ++k)
      {
        double const factor = clobber[k*genMaxWarmup+i]/anchor;
        gen_subtractRow(draft, k, i, factor);
        gen_subtractRow(clobber, k, i, factor);
        // Stabilize.
        clobber[k*genMaxWarmup+i] = 0.0;
      }
    }

    // Back-substitute.
    for (std::size_t rev_i = 0; rev_i < genMaxWarmup; ++rev_i)
    {
      std::size_t const i = genMaxWarmup - rev_i - 1;
      double const anchor = clobber[i*genMaxWarmup+i];
      gen_divideRow(draft, i, anchor);
      gen_divideRow(clobber, i, anchor);
      // Stabilize.
      clobber[i*genMaxWarmup+i] = 1.0;

      // Apply backward.
      for (std::size_t rev_k = rev_i+1; rev_k < genMaxWarmup; ++rev_k)
      {
        std::size_t const k = genMaxWarmup - rev_k - 1;
        double const factor = clobber[k*genMaxWarmup+i];
        gen_subtractRow(draft, k, i, factor);
        gen_subtractRow(clobber, k, i, factor);
        // Stabilize.
        clobber[k*genMaxWarmup+i] = 0.0;
      }
    }
    out = draft;
    return true;
  }

  static double gen_virtualOrtho(std::vector<SampleU32> const& channel, std::size_t r, std::size_t c) noexcept
  {
    if (channel.size() < genMaxWarmup || r >= channel.size() - genMaxWarmup)
      return 0.0;
    return static_cast<double>(static_cast<int>(channel[genMaxWarmup+r-c-1]));
  }
  static double gen_virtualTranspose(std::vector<SampleU32> const& channel, std::size_t r, std::size_t c) noexcept
  {
    return gen_virtualOrtho(channel, c, r);
  }

  static constexpr int gen_coeffClamp(double x)
  {
    return x >= 16383.0 ? 16383 : (x <= -16383.0 ? -16383 : static_cast<int>(x));
  }

  static bool generate_coeffs(Generator& gen)
  {
    auto const& channel = gen.stage[gen.channel_index];
    if (channel.size() <= genMaxWarmup)
      return false;
    // Compose the linear regression.
    GenMatrix aTa = {};
    std::size_t const constraint = channel.size() - genMaxWarmup;
    for (unsigned j = 0; j < aTa.size(); ++j)
    {
      unsigned const row = j/genMaxWarmup;
      unsigned const col = j%genMaxWarmup;
      double sum = 0.0;
      for (std::size_t k = 0; k < constraint; ++k)
        sum += gen_virtualTranspose(channel, row, k) * gen_virtualOrtho(channel, k, col);
      aTa[j] = sum;
    }

    std::array<double, genMaxWarmup> aTb = {};
    for (unsigned i = 0; i < aTb.size(); ++i)
    {
      double sum = 0.0;
      for (std::size_t k = 0; k < constraint; ++k)
        sum += gen_virtualTranspose(channel, i, k) * static_cast<int>(channel[k+genMaxWarmup]);
      aTb[i] = sum;
    }

    // Invert the matrix.
    GenMatrix aTa_inv = {};
    if (!gen_matinv(aTa_inv, aTa))
      return false;

    // Compute $\hat{x}$.
    std::array<double, genMaxWarmup> coeffs_draft = {};
    for (std::size_t i = 0; i < coeffs_draft.size(); ++i)
    {
      double sum = 0.0;
      for (std::size_t k = 0; k < genMaxWarmup; ++k)
        sum += aTa_inv[i*genMaxWarmup + k] * aTb[k];
      coeffs_draft[i] = sum;
    }

    // Decide on the coefficients.
    unsigned coeff_count = genMaxWarmup;
    // Decide on the shift amount.
    int shift = (gen.frame.sample_bits/2);
    for (std::size_t i = coeff_count; i < channel.size(); ++i)
    {
      double component = 0.0;
      for (unsigned k = 0; k < coeff_count; ++k)
        component += std::fabs(coeffs_draft[k] * static_cast<int>(channel[i-k-1]));
      int bit_width = 0;
      std::frexp(component, &bit_width);
      if (bit_width + shift <= 31)
        continue;
      else if (bit_width > 31)
        return false;
      shift = 31-bit_width;
    }
    gen.shift() = static_cast<unsigned char>(shift);
    gen.coeffs = {};
    gen.past = {};
    for (unsigned coeff_i = 0; coeff_i < coeff_count; ++coeff_i)
    {
      gen.coeffs[coeff_i] = gen_coeffClamp(std::ldexp(coeffs_draft[coeff_i], static_cast<int>(shift)));
    }
    gen.stash.front() = static_cast<unsigned char>(31+coeff_count);
    return true;
  }

  void gen_postprocessCoeffs(Generator& gen)
  {
    int bitcount = 0;
    for (int coeff : gen.coeffs)
    {
      if (int const bits = gen_measureCoeff(coeff); bits > bitcount)
        bitcount = bits;
    }
    gen.bitlen() = static_cast<unsigned char>(bitcount);
  }

  void generate_loadSamples(Generator& gen)
  {
    gen.pos = 0;
    gen.length = 0;
    if (gen.channel_index > 0)
    {
      // Generate subframe coefficients.
      if (!generate_coeffs(gen))
        gen.stash.front() = 1;
      return;
    }
    auto const count = channel_count(gen.frame.channels);
    for (unsigned i = 0; i < count; ++i)
    {
      auto& channel = gen.stage[i];
      channel.resize(gen.frame.block_size);
      std::fill(channel.begin(), channel.end(), 0);
      gen.src_ptr->give(channel.data(), channel.size(), gen.sample_pos, i);
    }
    // Negotiate channels.
    generate_resolveSides(gen);
    // Generate subframe coefficients.
    if (!generate_coeffs(gen))
      gen.stash.front() = 1;
  }

  static constexpr SampleU32 gen_fold(SampleU32 x)
  {
      return (x & 0x80000000) ? ~(x << 1u) : (x << 1u);
  }

  static void generate_calculateRiceBySpan(Generator& gen) noexcept
  {
    auto& channel = gen.stage[gen.channel_index];
    std::size_t const divisions = channel.size() >> gen.fence();
    std::size_t const start_shifted = divisions > 0 ? (gen.pos  - gen.pos % divisions) : 0;
    std::size_t const stop = start_shifted + divisions;
    unsigned averager = 0;
    if (stop <= gen.pos)
    {
      gen.trap();
      return;
    }
    std::size_t const this_division = stop - gen.pos;
    gen.length = static_cast<unsigned>(stop);
    for (std::size_t j = gen.pos; j < stop; ++j)
    {
      int const sample = channel[j];
      int predict = 0;
      // Apply to coefficients.
      for (std::size_t i = 0; i < gen.coeffs.size(); ++i)
        predict += gen.coeffs[i] * gen.past[i];
      auto const shifted_predict = rightShift(predict, gen.shift());
      auto const residual = channel[j] - shifted_predict;
      auto const prefold = gen_fold(residual);
      auto const crumb_size = gen_measureResidual(prefold);
      averager += crumb_size;
      channel[j] = prefold;
      gen.record(sample);
    }
    std::size_t const upperBound = (gen.ricelen() > 4 ? 30 : 14);
    auto const pre_rice = std::min<std::size_t>(upperBound, averager / this_division);
    std::size_t total = pre_rice * this_division;
    for (std::size_t j = gen.pos; j < stop; ++j)
    {
      total += (channel[j] >> pre_rice);
    }
    // Total is a bit count.
    if (total >= this_division * gen.frame.sample_bits)
    {
      // TODO: Escape this section.
    }
    gen.ash() = 0;
    gen.rice() = static_cast<unsigned char>(pre_rice);
  }

  unsigned generate_residue(Generator& gen, std::vector<SampleU32>& channel) noexcept
  {
    auto& sample = channel[gen.pos];
    auto const partition = static_cast<SampleU32>(1u<<gen.rice());
    unsigned out_bit = {};
    switch (gen.ash())
    {
    case 0:
      gen.ash() = 1;
      [[fallthrough]];
    case 1:
      if (sample >= partition)
      {
        sample -= partition;
        return 0;
      }
      out_bit = 1;
      if (gen.rice() == 0)
        break;
      gen.ash() = 2;
      gen.bitpos() = 0;
      return out_bit;
    default:
      out_bit = (sample >> (gen.rice() - gen.bitpos() - 1))&1u;
      gen.bitpos() += 1;
      if (gen.bitpos() >= gen.rice())
        break;
      return out_bit;
    }
    gen.ash() = 0;
    gen.pos += 1;
    if (gen.pos >= channel.size())
    {
      gen.channel_index += 1;
      gen.state = (gen.channel_index >= channel_count(gen.frame.channels)
        ? State::SubframeEnding : State::Subframe_Line);
      gen.pos = 0;
    }
    else if (gen.pos >= gen.length)
      gen.state = State::ResidueParameter;
    return out_bit;
  }

  static void gen_postWarmup(Generator& gen)
  {
    gen.pos = 0;
    switch (gen.state)
    {
    case State::Const:
    case State::Verbatim:
      gen.channel_index += 1;
      gen.state = (gen.channel_index >= channel_count(gen.frame.channels)
        ? State::SubframeEnding : State::Subframe_Line);
      break;
    default:
      gen_postprocessCoeffs(gen);
      gen.state = State::CoeffBits;
      break;
    }
  }


  unsigned char generate_subframe(Generator& gen)
  {
    unsigned out_bit = {};
    auto& channel = gen.stage[gen.channel_index];
    switch (gen.state)
    {
    case State::Subframe_Line:
      // Grab a block.
      if (!gen.src_ptr)
      {
        gen.trap();
        return 1;
      }
      gen.stash = {};
      generate_loadSamples(gen);
      gen.state = State::SubframeInfix;
      return 0;
    case State::SubframeInfix:
      out_bit = (gen.stash.front() >> (5-gen.pos));
      gen.pos += 1;
      if (gen.pos >= 6)
        gen.state = State::Wasted;
      return static_cast<unsigned char>(out_bit);
    case State::Wasted:
      gen.bitlen() = gen.warm_bits();
      gen.bitpos() = 0;
      gen.pos = 0;
      if (gen.stash.front() >= 32)
      {
        gen.state = State::LinearWarmup;
        gen.length = (gen.stash.front()-31);
      }
      else if (gen.stash.front() == 1)
      {
        gen.state = State::Verbatim;
        gen.length = static_cast<unsigned>(channel.size());
      }
      else if (gen.stash.front() == 0)
      {
        gen.state = State::Const;
        gen.length = 1;
      }
      else
        gen.trap();
      return 0;
    case State::Const:
    case State::Verbatim:
    case State::LinearWarmup:
      assert(gen.pos < channel.size());
      out_bit = ((channel[gen.pos]>>(gen.bitlen()-gen.bitpos()-1))&1u);
      gen.bitpos() += 1;
      if (gen.bitpos() < gen.bitlen())
        return out_bit;
      gen.record(static_cast<int>(channel[gen.pos]));
      gen.pos += 1;
      gen.bitpos() = 0;
      if (gen.pos >= gen.length)
        gen_postWarmup(gen);
      return static_cast<unsigned char>(out_bit);
    case State::CoeffBits:
      out_bit = ((gen.bitlen()-1u) >> (3-gen.pos))&1u;
      gen.pos += 1;
      if (gen.pos >= 4)
      {
        gen.state = State::RightShift;
        gen.pos = 0;
      }
      return static_cast<unsigned char>(out_bit);
    case State::RightShift:
      out_bit = (gen.shift() >> (4-gen.pos))&1u;
      gen.pos += 1;
      if (gen.pos >= 5)
      {
        gen.state = State::Coefficients;
        gen.pos = 0;
        gen.bitpos() = 0;
        gen.length = gen.stash.front()-31;
      }
      return static_cast<unsigned char>(out_bit);
    case State::Coefficients:
      out_bit = ((gen.coeffs[gen.pos]>>(gen.bitlen()-gen.bitpos()-1))&1u);
      gen.bitpos() += 1;
      if (gen.bitpos() < gen.bitlen())
        return out_bit;
      gen.pos += 1;
      gen.bitpos() = 0;
      if (gen.pos >= gen.length)
      {
        gen.pos = 0;
        gen.state = State::ResiduePrefix;
        gen.ricelen() = (gen.frame.sample_bits > 16 ? 5 : 4);
        gen.ricePrefix() = gen.ricelen() - 4;
      }
      return static_cast<unsigned char>(out_bit);
    case State::ResiduePrefix:
      out_bit = (gen.ricePrefix() >> (1-gen.pos));
      gen.pos += 1;
      if (gen.pos >= 2)
      {
        // Restore sample index from header.
        unsigned char const header = gen.stash.front();
        gen.pos = (header >= 32 ? header-31 : header-8);
        gen.state = State::Fence;
        gen.bitpos() = 0;
      }
      return out_bit;
    case State::Fence:
      out_bit = (gen.fence() >> (3-gen.bitpos()));
      gen.bitpos() += 1;
      if (gen.bitpos() >= 4)
      {
        gen.state = State::ResidueParameter;
        gen.bitpos() = 0;
        generate_calculateRiceBySpan(gen);
      }
      return 0;
    case State::ResidueParameter:
      out_bit = (gen.rice() >> (gen.ricelen()-gen.bitpos()-1));
      gen.bitpos() += 1;
      if (gen.bitpos() >= gen.ricelen())
      {
        gen.state = State::Residue;
        gen.bitpos() = 0;
      }
      return out_bit;
    case State::Residue:
      return generate_residue(gen, channel);
    case State::SubframeEnding:
      return 0;
    case State::Broken:
      return 1;
    default:
      gen.trap();
      return 0;
    }
  }
#pragma endregion

#pragma region "ScarfSparrow/Flac/Generator / namespace-local"
  std::size_t generate_sync(Generator& gen, unsigned char* ptr, std::size_t len)
  {
    for (std::size_t i = 0; i < len; ++i)
    {
      if (gen.broken() || gen.last)
        return i;
      switch (gen.state)
      {
      case State::Sync:
        if (gen.pos == 0)
        {
          if (!generate_sync_prepare(gen))
            return i;
        }
        ptr[i] = gen.stash[gen.pos];
        gen.cycleSyncSum(gen.stash[gen.pos]);
        gen.pos += 1;
        if (gen.pos >= 4)
        {
          gen.state = State::Coded;
          gen.pos = 0;
        }
        break;
      case State::Coded:
        if (gen.pos == 0)
          generate_coded(gen);
        ptr[i] = gen.stash[gen.pos];
        gen.cycleSyncSum(gen.stash[gen.pos]);
        gen.pos += 1;
        if (gen.pos >= gen.length)
          generate_postCoded(gen);
        break;
      case State::BlockSize:
      case State::Hertz:
      case State::TenHertz:
        ptr[i] = gen.stash[gen.pos];
        gen.cycleSyncSum(gen.stash[gen.pos]);
        if (gen.pos >= 2)
          generate_postCoded(gen);
        break;
      case State::PrefixChecksum:
        ptr[i] = gen.sync_crc;
        gen.cycleFootSum(gen.sync_crc);
        gen.channel_index = 0;
        gen.state = State::Subframe_Line;
        break;
      case State::SubframeEnding:
        ptr[i] = (gen.foot_crc >> ((1 - gen.pos)*8));
        gen.pos += 1;
        if (gen.pos >= 2)
        {
          gen.sample_pos += gen.stage.front().size();
          gen.state = State::Sync;
          gen.pos = 0;
          gen.length = 0;
        }
        break;
      default:
        if (gen.state < State::Subframe_Line)
        {
          gen.trap();
          return i;
        }
        ptr[i] = 0;
        for (int j = 7; j >= 0; --j)
        {
          gen.fullbit = static_cast<unsigned char>(j);
          ptr[i] |= ((generate_subframe(gen)&1u) << j);
        }
        gen.cycleFootSum(ptr[i]);
        break;
      }
    }
    return len;
  }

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
          gen.state = State::MetaHeader;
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
          gen.state = (gen.meta_padding > 0 ? State::Padding : State::Sync);
        }
        break;
      case State::MetaHeader:
        ptr[i] = emptyComment[gen.pos];
        if (gen.pos == 0 && gen.seeks.empty() && gen.meta_padding == 0)
          ptr[i] |= 128;
        gen.pos += 1;
        if (gen.pos < emptyComment.size())
          break;
        gen.pos = 0;
        if (!gen.seeks.empty())
          gen.state = State::SeekInfo;
        else if (gen.meta_padding > 0)
          gen.state = State::Padding;
        else
          gen.state = State::Sync;
        break;
      case State::Padding:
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
        {
          gen.pos = 0;
          gen.state = State::Sync;
        }
        break;
      case State::Broken:
        return 0;
      default:
        if (!generate_sync(gen, &ptr[i], 1))
          return i;
        break;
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
