
add_executable(scarfsparrow_ex_zero "ex_zero.cpp")
target_link_libraries(scarfsparrow_ex_zero
  PUBLIC scarfsparrow_allegro scarfsparrow_core AllegroBox)

add_executable(scarfsparrow_ex_rand "ex_rand.cpp")
target_link_libraries(scarfsparrow_ex_rand
  PUBLIC scarfsparrow_allegro scarfsparrow_core AllegroBox)

add_executable(scarfsparrow_ex_square "ex_square.cpp")
target_link_libraries(scarfsparrow_ex_square
  PUBLIC scarfsparrow_allegro scarfsparrow_core AllegroBox)

add_executable(scarfsparrow_ex_saw "ex_saw.cpp")
target_link_libraries(scarfsparrow_ex_saw
  PUBLIC scarfsparrow_allegro scarfsparrow_core AllegroBox)

add_executable(scarfsparrow_ex_xiphos "ex_xiphos.cpp")
target_link_libraries(scarfsparrow_ex_xiphos
  PUBLIC scarfsparrow_allegro scarfsparrow_core AllegroBox)

add_executable(scarfsparrow_ex_ssmidi "ex_ssmidi.cpp")
target_link_libraries(scarfsparrow_ex_ssmidi
  PUBLIC scarfsparrow_allegro scarfsparrow_core scarfsparrow_midi AllegroBox)

add_executable(scarfsparrow_ex_midipad "ex_midipad.cpp")
target_link_libraries(scarfsparrow_ex_midipad
  PUBLIC scarfsparrow_allegro scarfsparrow_core scarfsparrow_midi AllegroBox)

add_executable(scarfsparrow_ex_polypad "ex_polypad.cpp")
target_link_libraries(scarfsparrow_ex_polypad
  PUBLIC scarfsparrow_allegro scarfsparrow_core scarfsparrow_midi AllegroBox)

add_executable(scarfsparrow_ex_graphpad "ex_graphpad.cpp")
target_link_libraries(scarfsparrow_ex_graphpad
  PUBLIC scarfsparrow_allegro scarfsparrow_core scarfsparrow_midi AllegroBox)

add_executable(scarfsparrow_ex_notes "ex_notes.cpp")
target_link_libraries(scarfsparrow_ex_notes
  PUBLIC scarfsparrow_allegro scarfsparrow_core scarfsparrow_midi AllegroBox)

add_executable(scarfsparrow_ex_freeverb "ex_freeverb.cpp")
target_link_libraries(scarfsparrow_ex_freeverb
  PUBLIC scarfsparrow_allegro scarfsparrow_fx scarfsparrow_core scarfsparrow_midi AllegroBox)

add_executable(scarfsparrow_ex_flacinfo "ex_flacinfo.cpp")
target_link_libraries(scarfsparrow_ex_flacinfo
  PUBLIC scarfsparrow_flac)

add_executable(scarfsparrow_ex_flactest "ex_flactest.cpp")
target_link_libraries(scarfsparrow_ex_flactest
  PUBLIC scarfsparrow_flac)

add_executable(scarfsparrow_ex_flacplay "ex_flacplay.cpp")
target_link_libraries(scarfsparrow_ex_flacplay
  PUBLIC scarfsparrow_flac scarfsparrow_allegro scarfsparrow_core AllegroBox)

add_executable(scarfsparrow_ex_flacchurn "ex_flacchurn.cpp")
target_link_libraries(scarfsparrow_ex_flacchurn
  PUBLIC scarfsparrow_flac scarfsparrow_core)
