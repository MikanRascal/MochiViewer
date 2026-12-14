# #703 RmlUi 6.3 local modification: a rounded corner is drawn as a curve, not a bevel.
# GetNumPoints gives a corner 3 + R / 6 points, so the kit's 6 dp control radius at UI scale 1 is four
# points (three 30-degree chords): the middle chord is a straight 45-degree bevel 0.2 px inside the true
# curve. A 1 px border (a focused field's accent outline, any outlined control) traces that polygon, so
# even perfect anti-aliasing draws a cut-off, stepped corner. The arc instead gets as many points as it
# needs to stay within 1/16 px of the circle (never fewer than upstream's, at most 100). Applied after
# PatchRmlUiBorderRadius.cmake to the fetched build copy, pinned by digest before and after.
set(_source "${RMLUI_SOURCE_DIR}/Source/Core/GeometryBackgroundBorder.cpp")
file(SHA256 "${_source}" _before)
if(_before STREQUAL "aaf92b496f77f56bc0ee1b9b8a90b7c73cb99baa132e0347da5a3e2fa107680a")
  return()
endif()
if(NOT _before STREQUAL "99cd961d9f58b14c915b32b7cc27c56ab3b7aeb5734f7bde9ecbadcd103b120c")
  message(FATAL_ERROR "RmlUi arc points patch requires 6.3 GeometryBackgroundBorder.cpp with the border radius patch")
endif()
file(READ "${_source}" _text)
set(_needle [=[int GeometryBackgroundBorder::GetNumPoints(float R) const
{
	return Math::Clamp(3 + Math::RoundToInteger(R / 6.f), 2, 100);
}
]=])
set(_fixed [=[int GeometryBackgroundBorder::GetNumPoints(float R) const
{
	// Slipstream #703: as many points as keep each chord within 1/16 px of the circle (its sagitta,
	// R (1 - cos(step / 2))), never fewer than upstream's 3 + R / 6, at most 100. Upstream's four points
	// for a 6 px radius bevel the corner by 0.2 px: a 1 px border's curve then looks cut off and stepped.
	const int upstream = Math::Clamp(3 + Math::RoundToInteger(R / 6.f), 2, 100);
	const float tolerance = 1.f / 16.f;
	if (!(R > tolerance))
		return upstream;
	const float step = 2.f * Math::ACos(1.f - tolerance / R);
	const int chords = Math::RoundUpToInteger(0.5f * Math::RMLUI_PI / step);
	return Math::Clamp(Math::Max(upstream, chords + 1), 2, 100);
}
]=])
string(FIND "${_text}" "${_needle}" _found)
if(_found LESS 0)
  message(FATAL_ERROR "Pinned RmlUi GetNumPoints changed")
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
if(NOT _after STREQUAL "aaf92b496f77f56bc0ee1b9b8a90b7c73cb99baa132e0347da5a3e2fa107680a")
  message(FATAL_ERROR "Unexpected RmlUi arc points patch output")
endif()
