
set(freeverb_COMPONENTS
  "Components/allpass.cpp"
  "Components/allpass.hpp"
  "Components/comb.cpp"
  "Components/comb.hpp"
  "Components/revmodel.cpp"
  "Components/revmodel.hpp"
  "Components/tuning.h"
  "Components/denormals.h"
)

add_library(freeverb STATIC ${freeverb_COMPONENTS})
