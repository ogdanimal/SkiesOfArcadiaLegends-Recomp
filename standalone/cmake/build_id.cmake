# Writes OUT (build_id.h) with the commit of SRC, at every build; the file only changes with the commit, so nothing else is
# compiled again. "+" behind it: files of the repository itself were changed (not the submodules, our patches change those).
find_program(GIT_PROGRAM git)
set(id "unknown")
if(GIT_PROGRAM)
  execute_process(COMMAND "${GIT_PROGRAM}" -C "${SRC}" rev-parse --short=10 HEAD
                  OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE failed)
  if(NOT failed AND head MATCHES "^[0-9a-f]+$")
    set(id "${head}")
    execute_process(COMMAND "${GIT_PROGRAM}" --no-optional-locks -C "${SRC}" status --porcelain --untracked-files=no --ignore-submodules=all
                    OUTPUT_VARIABLE changed ERROR_QUIET)
    if(NOT "${changed}" STREQUAL "")
      string(APPEND id "+")
    endif()
  endif()
endif()
set(text "#define SKIES_BUILD_ID \"${id}\"\n")
set(old "")
if(EXISTS "${OUT}")
  file(READ "${OUT}" old)
endif()
if(NOT "${old}" STREQUAL "${text}")
  file(WRITE "${OUT}" "${text}")
endif()
