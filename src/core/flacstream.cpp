
#include "flacstream.hpp"
#include "sample.hpp"
#include "../flac/parse.hpp"
#include "../flac/gen.hpp"
#include "../../deps/json11-master/json11.hpp"
#include <fstream>
#include <cstring>

namespace ScarfSparrow
{
#pragma region "ScarfSparrow/FlacStream / static"
  bool flacstream_generate(Flac::Generator& g, std::ostream& out)
  {
    static constexpr std::size_t MaxIterations = 123456;
    std::array<char, 2048> text = {};
    std::array<unsigned char, 2048> utext = {};
    for (std::size_t j = 0; j < MaxIterations; ++j)
    {
      if (g.broken())
        return false;
      std::size_t const len = Flac::generate(g, utext.data(), utext.size());
      if (len == 0)
        break;
      std::memcpy(text.data(), utext.data(), len);
      out.write(text.data(), len);
      if (!out)
        return false;
      if (!g.frame_latch)
        return true;
    }
    return !g.broken();
  }
#pragma endregion

#pragma region "ScarfSparrow/FlacDefaultSink / implementation(ScarfSparrow/Flac/Sink)"
  void FlacDefaultSink::take(SampleU32 const* samples, std::size_t count, std::size_t, unsigned channel)
  {
    channels[channel].take(samples, count);
  }

  void FlacDefaultSink::streamInfo(Flac::StreamInfo const& info)
  {
    active = info.channels;
    hz = info.hz;
  }
#pragma endregion

#pragma region "ScarfSparrow/FlacIStreamNode / implementation(Node)"
  unsigned FlacIStreamNode::countInputs() const noexcept
  {
    return 0;
  }

  PortInfo FlacIStreamNode::describeInput(unsigned i) const noexcept
  {
    return {};
  }

  unsigned FlacIStreamNode::countOutputs() const noexcept
  {
    return sink.active;
  }

  PortInfo FlacIStreamNode::describeOutput(unsigned i) const noexcept
  {
    return i < sink.active ? PortInfo{PortType::PCM, 2048} : PortInfo{};
  }

  NodeEndMark FlacIStreamNode::endOfOutput() const noexcept
  {
    return end ? NodeEndMark::Done : NodeEndMark::More;
  }

  bool FlacIStreamNode::do_configure(std::string_view json, Factory const& factory)
  {
    std::string err;
    auto cfg = json11::Json::parse(std::string(json), err);
    std::string path;
    if (!err.empty())
      return false;
    else if (cfg.is_string())
      path = cfg.string_value();
    else if (cfg.is_object())
    {
      auto const& obj = cfg.object_items();
      if (auto const it = obj.find("path"); it != obj.end())
        path = it->second.string_value();
      // TODO: More parameters.
    }
    return try_open(path);
  }

  unsigned FlacIStreamNode::do_run(std::vector<PortInput> const& inputs, std::vector<PortOutput> const& outputs,
    SampleInfo const& info) noexcept
  {
    if (end)
      return 0;
    // Dump samples into output ports.
    std::size_t const out_count = outputs.front().size();
    auto const channels = std::min<std::size_t>(outputs.size(), sink.channels.size());
    for (std::size_t i = 0; i < out_count; ++i)
    {
      if (sink.channels.front().empty() && !next_frame())
        return static_cast<unsigned>(i);
      for (std::size_t j = 0; j < channels; ++j)
        outputs[j][i] = sink.channels[j].pop();
    }
    return static_cast<unsigned>(out_count);
  }
#pragma endregion

#pragma region "ScarfSparrow/FlacIStreamNode / methods"
  bool FlacIStreamNode::try_open(std::string const& path)
  {
    // Try to open the file.
    stream.emplace(path, std::ios_base::binary);
    if (!*stream)
      return false;
    used = 0;
    total = 0;
    end = false;
    buffer = {};
    return next_frame();
  }

  bool FlacIStreamNode::next_frame()
  {
    if (end)
      return false;
    parser.frame_latch = true;
    parser.sink_ptr = &sink;
    for (std::size_t i = 0; i < 131073; ++i)
    {
      if (parser.broken() || !parser.frame_latch)
        break;
      if (used >= total)
      {
        total = 0;
        used = 0;
        std::array<char, 2048> countersigned = {};
        stream->read(countersigned.data(), countersigned.size());
        total = static_cast<unsigned>(stream->gcount());
        if (total == 0)
        {
          end = true;
          break;
        }
        std::memcpy(buffer.data(), countersigned.data(), total);
      }
      std::size_t const start = parser.fullpos;
      Flac::parse(parser, buffer.data()+used, total-used);
      used += (parser.fullpos - start);
    }
    return !parser.broken();
  }
#pragma endregion

#pragma region "ScarfSparrow/FlacDefaultSource / implementation(ScarfSparrow/Flac/Source)"
  void FlacDefaultSource::give(SampleU32* samples, std::size_t count, std::size_t pos, unsigned channel)
  {
    if (channel >= channels.size())
      return;
    channels[channel].give(samples, count);
  }
  void FlacDefaultSource::streamPrepare(Flac::StreamInfo& info)
  {
    info.channels = active;
    if (box_size > 16 && box_size <= 65535)
    {
      info.min_block = box_size;
      info.max_block = box_size;
    }
    info.hz = hz;
    info.sample_bits = 16;
  }
  void FlacDefaultSource::framePrepare(Flac::FrameInfo& frame)
  {
    frame.block_size = static_cast<unsigned short>(channels.front().size());
  }
#pragma endregion

#pragma region "ScarfSparrow/FlacOStreamNode / implementation(Node)"
  unsigned FlacOStreamNode::countInputs() const noexcept
  {
    return src.active;
  }
  PortInfo FlacOStreamNode::describeInput(unsigned i) const noexcept
  {
    return i < src.active ? PortInfo{PortType::PCM, 2048} : PortInfo{};
  }
  unsigned FlacOStreamNode::countOutputs() const noexcept
  {
    return 0;
  }
  PortInfo FlacOStreamNode::describeOutput(unsigned i) const noexcept
  {
    return {};
  }
  NodeEndMark FlacOStreamNode::endOfOutput() const noexcept
  {
    return NodeEndMark::Unknown;
  }

  bool FlacOStreamNode::do_configure(std::string_view json, Factory const& factory)
  {
    std::string err;
    auto cfg = json11::Json::parse(std::string(json), err);
    std::string path;
    if (!err.empty())
      return false;
    else if (cfg.is_string())
      path = cfg.string_value();
    else if (cfg.is_object())
    {
      auto const& obj = cfg.object_items();
      if (auto const it = obj.find("path"); it != obj.end())
        path = it->second.string_value();
      if (auto const it = obj.find("channels"); it != obj.end())
      {
        double const num = it->second.number_value();
        if (num < 1.0 || num > 8.0)
          return false;
        src.active = static_cast<unsigned>(num);
      }
      // TODO: More parameters.
    }
    return try_open(path);
  }

  unsigned FlacOStreamNode::do_run(std::vector<PortInput> const& inputs, std::vector<PortOutput> const& outputs,
    SampleInfo const& info) noexcept
  {
    if (end)
      return 0;
    if (src.hz == 0)
    {
      // Skip over the StreamInfo.
      src.hz = info.hz;
      src.box_size = static_cast<unsigned>(inputs.front().size());
      src.active = static_cast<unsigned>(inputs.size());
      next_frame();
    }
    // Dump samples into source.
    std::size_t const out_count = inputs.front().size();
    auto const channels = std::min<std::size_t>(inputs.size(), src.channels.size());
    for (std::size_t i = 0; i < out_count; ++i)
    {
      if (src.channels.front().size() >= src.box_size && !next_frame())
        return static_cast<unsigned>(i);
      for (std::size_t j = 0; j < channels; ++j)
        src.channels[j].push(inputs[j][i]);
    }
    return static_cast<unsigned>(out_count);
  }
#pragma endregion

#pragma region "ScarfSparrow/FlacOStreamNode / methods"
  bool FlacOStreamNode::setChannels(unsigned num) noexcept
  {
    if (num == 0 || num > 8 || gen.state != Flac::State::None)
      return false;
    src.active = num;
    return true;
  }

  bool FlacOStreamNode::try_open(std::string const& path)
  {
    flush();
    // Try to open the file.
    stream.emplace(path, std::ios_base::binary);
    if (!*stream)
      return false;
    used = 0;
    total = 0;
    end = false;
    buffer = {};
    gen.src_ptr = &src;
    return true;
  }

  bool FlacOStreamNode::flush()
  {
    if (src.channels.front().empty() || !stream->is_open())
      return true;
    bool const ok = next_frame();
    end = true;
    return ok;
  }

  FlacOStreamNode::~FlacOStreamNode()
  {
    flush();
  }

  bool FlacOStreamNode::next_frame()
  {
    if (end)
      return false;
    gen.frame_latch = true;
    if (!flacstream_generate(gen, *stream))
    {
      end = true;
      return false;
    }
    return true;
  }
#pragma endregion
}
