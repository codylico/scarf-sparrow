
#include "freeverb.hpp"
#include "../core/sample.hpp"
#include "../../deps/freeverb/Components/revmodel.hpp"
#include "../../deps/json11-master/json11.hpp"
#include <algorithm>

namespace ScarfSparrow::Fx {
#pragma region "ScarfSparrow/Fx/FreeverbNode / implementation(Node)"
  unsigned FreeverbNode::countInputs() const noexcept
  {
    return 2;
  }
  PortInfo FreeverbNode::describeInput(unsigned i) const noexcept
  {
    return i < 2 ? PortInfo{PortType::PCM, 128} : PortInfo{};
  }
  unsigned FreeverbNode::countOutputs() const noexcept
  {
    return 2;
  }
  PortInfo FreeverbNode::describeOutput(unsigned i) const noexcept
  {
    return i < 2 ? PortInfo{PortType::PCM, 128} : PortInfo{};
  }
  NodeEndMark FreeverbNode::endOfOutput() const noexcept
  {
    return NodeEndMark::Unknown;
  }

  bool FreeverbNode::reserveSamples(unsigned samples_per_frame)
  {
    slide_out.resize(samples_per_frame*2);
    slide_in.resize(samples_per_frame*2);
    return true;
  }

  bool FreeverbNode::do_configure(std::string_view json, Factory const&)
  {
    std::string err;
    auto cfg = json11::Json::parse(std::string(json), err);
    if (!err.empty() || !cfg.is_object())
      return false;
    auto const& obj = cfg.object_items();
    if (auto const it = obj.find("roomsize"); it != obj.end())
      model->setroomsize(static_cast<float>(it->second.number_value()));
    if (auto const it = obj.find("damp"); it != obj.end())
      model->setdamp(static_cast<float>(it->second.number_value()));
    if (auto const it = obj.find("wet"); it != obj.end())
      model->setwet(static_cast<float>(it->second.number_value()));
    if (auto const it = obj.find("dry"); it != obj.end())
      model->setdry(static_cast<float>(it->second.number_value()));
    if (auto const it = obj.find("width"); it != obj.end())
      model->setwidth(static_cast<float>(it->second.number_value()));
    if (auto const it = obj.find("mode"); it != obj.end())
      model->setmode(static_cast<float>(it->second.number_value()));
    return true;
  }
  unsigned FreeverbNode::do_run(std::vector<PortInput> const& inputs, std::vector<PortOutput> const& outputs,
      SampleInfo const& info) noexcept
  {
    auto& inputL = inputs.front();
    auto& inputR = inputs.at(1);
    auto const truncate = std::min<std::size_t>(slide_in.size()/2, inputL.size());
    // Transfer to slide in.
    for (std::size_t i = 0; i < truncate; ++i)
    {
      slide_in[i*2] = sampleToUnit(inputL[i]);
      slide_in[i*2+1] = sampleToUnit(inputR[i]);
    }
    // Run the model.
    model->processreplace(&slide_in[0], &slide_in[1], &slide_out[0], &slide_out[1], truncate, 2);
    // Transfer from slide out.
    auto& outputL = outputs.front();
    auto& outputR = outputs.at(1);
    for (std::size_t i = 0; i < truncate; ++i)
    {
      outputL[i] = sampleFromUnit(slide_out[i*2]);
      outputR[i] = sampleFromUnit(slide_out[i*2+1]);
    }
    return static_cast<unsigned>(truncate);
  }
#pragma endregion

#pragma region "ScarfSparrow/Fx/FreeverbNode / methods"
  FreeverbNode::FreeverbNode()
    : model(std::make_unique<revmodel>())
  {
  }

  FreeverbNode::~FreeverbNode() = default;
#pragma endregion
}
