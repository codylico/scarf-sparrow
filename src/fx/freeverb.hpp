
#include "../core/node.hpp"
#include <vector>
#include <memory>
#include <cstddef>

class revmodel;

namespace ScarfSparrow::Fx
{
  class FreeverbNode : public Node
  {
  private:
    std::unique_ptr<revmodel> model;
    std::vector<float> slide_in;
    std::vector<float> slide_out;
  public:
    FreeverbNode();
    ~FreeverbNode();
    unsigned countInputs() const noexcept override;
    PortInfo describeInput(unsigned i) const noexcept override;
    unsigned countOutputs() const noexcept override;
    PortInfo describeOutput(unsigned i) const noexcept override;
    NodeEndMark endOfOutput() const noexcept override;
    bool reserveSamples(unsigned samples_per_frame) override;
  protected:
    bool do_configure(std::string_view json, Factory const&) override;
    unsigned do_run(std::vector<PortInput> const& inputs, std::vector<PortOutput> const& outputs,
      SampleInfo const& info) noexcept override;
  private:
    void ensureSlides(std::size_t size);
  };
}
