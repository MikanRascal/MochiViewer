# #703 RmlUi 6.3 local modification: a rounded box's radii never overlap after rounding to pixels.
# ComputeBorderMetrics scales the radii so the curves fit, then rounds each to a whole pixel; a 20 dp
# pill at UI scale 1.25, 1.75 or 2.25 (25, 35, 45 px tall) has radii of 12.5 / 17.5 / 22.5 that round up
# past half its height, so its two curves overlap and a translucent background (the L$ chip, any
# chip or pill) is drawn twice in a thin sliver across the box: a line through its text. Such a side's
# radii are rounded down instead. Applied to the fetched build copy, pinned by digest before and after.
set(_source "${RMLUI_SOURCE_DIR}/Source/Core/GeometryBackgroundBorder.cpp")
file(SHA256 "${_source}" _before)
# Already applied: this patch's own output, or that output with PatchRmlUiArcPoints.cmake applied after it
# (a reconfigure runs both again over the patched copy).
if(_before STREQUAL "99cd961d9f58b14c915b32b7cc27c56ab3b7aeb5734f7bde9ecbadcd103b120c"
   OR _before STREQUAL "aaf92b496f77f56bc0ee1b9b8a90b7c73cb99baa132e0347da5a3e2fa107680a")
  return()
endif()
if(NOT _before STREQUAL "aa984f55603c900d98c37d8aba756ff9121e4bffd89dc1061fb95da84ef6453d")
  message(FATAL_ERROR "RmlUi border radius patch requires the pinned 6.3 GeometryBackgroundBorder.cpp")
endif()
file(READ "${_source}" _text)
set(_needle [=[		for (float& radius : outer_radii)
			radius = Math::Round(radius * scale_factor);
]=])
set(_fixed [=[		for (float& radius : outer_radii)
			radius = Math::Round(radius * scale_factor);

		// Slipstream #703: rounding can push the two radii of one side past its length (a 20 dp pill at UI scale
		// 1.75 is 35 px tall: 17.5 rounds to 18, 18 + 18 > 35). The curves then overlap and a translucent
		// background is drawn twice in a thin sliver across the box: a line through its text. Such a side's
		// radii are rounded down instead (the scaled radii fit, so their floors do).
		const auto fit = [&](int a, int b, float length) {
			if (outer_radii[a] + outer_radii[b] > length)
			{
				outer_radii[a] = Math::RoundDown(outer_radii_def[a] * scale_factor);
				outer_radii[b] = Math::RoundDown(outer_radii_def[b] * scale_factor);
			}
		};
		fit(TOP_LEFT, TOP_RIGHT, inner_size.x);
		fit(TOP_RIGHT, BOTTOM_RIGHT, inner_size.y);
		fit(BOTTOM_RIGHT, BOTTOM_LEFT, inner_size.x);
		fit(BOTTOM_LEFT, TOP_LEFT, inner_size.y);
]=])
string(FIND "${_text}" "${_needle}" _found)
if(_found LESS 0)
  message(FATAL_ERROR "Pinned border radius rounding changed")
endif()
string(REPLACE "${_needle}" "${_fixed}" _text "${_text}")
file(WRITE "${_source}" "${_text}")
if(CMAKE_HOST_WIN32)
  execute_process(COMMAND "${PYTHON_EXECUTABLE}" -c "import pathlib,sys; p=pathlib.Path(sys.argv[1]); p.write_bytes(p.read_bytes().replace(bytes([13,10]), bytes([10])))" "${_source}" RESULT_VARIABLE _lf_rc)
  if(NOT _lf_rc EQUAL 0)
    message(FATAL_ERROR "Failed to normalize LF endings for ${_source}")
  endif()
endif()
file(SHA256 "${_source}" _after)
if(NOT _after STREQUAL "99cd961d9f58b14c915b32b7cc27c56ab3b7aeb5734f7bde9ecbadcd103b120c")
  message(FATAL_ERROR "Unexpected RmlUi border radius patch output")
endif()
