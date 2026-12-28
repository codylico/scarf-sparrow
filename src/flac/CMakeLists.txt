
set(ScarfSparrow_Flac_SOURCES
  "api.cpp"
  "api.hpp"
  "parse.cpp"
  "parse.hpp"
  "gen.cpp"
  "gen.hpp"
)

add_library(scarfsparrow_flac STATIC "${ScarfSparrow_Flac_SOURCES}")
if (UNIX)
  find_library(unix_math NAMES m)
  target_link_libraries(scarfsparrow_flac PUBLIC "${unix_math}")
endif ()

target_link_libraries(scarfsparrow_flac)
target_compile_features(scarfsparrow_flac PUBLIC cxx_std_17)
