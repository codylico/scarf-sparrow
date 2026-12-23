
#include "flacstream.hpp"
#include "sample.hpp"
#include "../flac/parse.hpp"
#include "../../deps/json11-master/json11.hpp"
#include <fstream>

namespace ScarfSparrow
{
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
}
