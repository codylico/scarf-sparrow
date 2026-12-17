
set(ScarfSparrow_Fx_SOURCES
  "freeverb.cpp"
  "freeverb.hpp"
)

add_library(scarfsparrow_fx STATIC "${ScarfSparrow_Fx_SOURCES}")
if (UNIX)
  find_library(unix_math NAMES m)
  target_link_libraries(scarfsparrow_fx PUBLIC "${unix_math}")
endif ()

target_link_libraries(scarfsparrow_fx PRIVATE json11 PUBLIC freeverb scarfsparrow_core)
target_compile_features(scarfsparrow_fx PUBLIC cxx_std_17)
