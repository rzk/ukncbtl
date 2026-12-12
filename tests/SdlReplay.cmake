file(MAKE_DIRECTORY "${TEST_DIR}")
set(recording "${TEST_DIR}/replay-日本.ukr")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
  UKNCBTL_TEST_REPLAY_RECORD=1 "${APP}" --record-replay "${recording}"
  RESULT_VARIABLE result ERROR_VARIABLE error TIMEOUT 10)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "SDL replay recording failed (${result}): ${error}")
endif()

foreach(run RANGE 1 2)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEODRIVER=invalid SDL_AUDIODRIVER=invalid
    "${APP}" --verify-replay "${recording}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)
  if(NOT result STREQUAL "0" OR NOT output MATCHES "Verified 3 replay frames")
    message(FATAL_ERROR "Replay verification ${run} failed (${result}): ${output}${error}")
  endif()
endforeach()

set(invalid "${TEST_DIR}/invalid.ukr")
file(WRITE "${invalid}" "invalid replay")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEODRIVER=invalid SDL_AUDIODRIVER=invalid
  "${APP}" --verify-replay "${recording}" "${invalid}" "${recording}" --jobs 3
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)
string(REPLACE "\r\n" "\n" output "${output}")
string(CONCAT expected
  "${recording}: Verified 3 replay frames.\n"
  "${invalid}: Replay: invalid, truncated, or unsupported replay file.\n"
  "${recording}: Verified 3 replay frames.\n")
if(NOT result STREQUAL "1" OR NOT output STREQUAL expected)
  message(FATAL_ERROR "Batch verification lost a result or changed its order (${result}): ${output}${error}")
endif()

# Check the event packets so an empty input recording cannot pass the smoke test.
file(READ "${recording}" bytes HEX)
set(offset 32)
set(keys)
foreach(frame RANGE 1 3)
  string(SUBSTRING "${bytes}" ${offset} 2 low)
  math(EXPR offset "${offset} + 2")
  string(SUBSTRING "${bytes}" ${offset} 2 high)
  math(EXPR count "0x${high}${low}")
  math(EXPR offset "${offset} + 2")
  while(count GREATER 0)
    string(SUBSTRING "${bytes}" ${offset} 6 event)
    if(event MATCHES "^00(..)(..)$")
      list(APPEND keys "${CMAKE_MATCH_1}${CMAKE_MATCH_2}")
    endif()
    math(EXPR offset "${offset} + 12")
    math(EXPR count "${count} - 1")
  endwhile()
  math(EXPR offset "${offset} + 56")
endforeach()
list(LENGTH keys key_count)
if(NOT key_count EQUAL 2)
  message(FATAL_ERROR "Expected two recorded keyboard events, got '${keys}'")
endif()
list(GET keys 0 press)
list(GET keys 1 release)
string(SUBSTRING "${press}" 0 2 scan)
if(NOT press STREQUAL "${scan}01" OR NOT release STREQUAL "${scan}00")
  message(FATAL_ERROR "Expected a key press followed by a release, got '${keys}'")
endif()
