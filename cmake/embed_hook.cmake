if(NOT DEFINED OUTPUT OR NOT DEFINED HOOK_DLL)
  message(FATAL_ERROR "OUTPUT e HOOK_DLL sono obbligatori")
endif()

file(TO_NATIVE_PATH "${HOOK_DLL}" HOOK_DLL_NATIVE)
file(WRITE "${OUTPUT}" "#include \"resource.h\"\nIDR_HOOK_DLL RCDATA \"${HOOK_DLL_NATIVE}\"\n")
