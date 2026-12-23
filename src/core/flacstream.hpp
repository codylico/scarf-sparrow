
#pragma once

#include "node.hpp"
#include "sample.hpp"
#include "../flac/parse.hpp"
#include <fstream>
#include <string_view>
#include <optional>

namespace ScarfSparrow
{
  class Factory;

  class FlacDefaultSink : public Flac::Sink
  {
  public:
    std::array<Sample32Ring, 8> channels;
    unsigned active = 0;
    unsigned hz = 0;
    void take(SampleU32 const* samples, std::size_t count, std::size_t pos, unsigned channel) override;
    void streamInfo(Flac::StreamInfo const& info) override;
  };

  class FlacIStreamNode : public Node
  {
  private:
    FlacDefaultSink sink;
    Flac::Parser parser;
    bool end = false;
    std::optional<std::ifstream> stream;
    std::array<unsigned char, 2048> buffer = {};
    unsigned used = 0;
    unsigned total = 0;

  public:
    unsigned countInputs() const noexcept override;
    PortInfo describeInput(unsigned i) const noexcept override;
    unsigned countOutputs() const noexcept override;
    PortInfo describeOutput(unsigned i) const noexcept override;
    NodeEndMark endOfOutput() const noexcept override;
    /**
     * @brief Try to open a FLAC file.
     * @param path file path to FLAC file
     * @return whether the open succeeded
     */
    bool try_open(std::string const& path);

  protected:
    bool do_configure(std::string_view json, Factory const& factory) override;

    unsigned do_run(std::vector<PortInput> const& inputs, std::vector<PortOutput> const& outputs,
      SampleInfo const& info) noexcept override;
    bool next_frame();
  };
}
