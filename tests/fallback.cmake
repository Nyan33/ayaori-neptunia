# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.20)
# A fresh directory avoids picking up a previous skin from a developer build.
string(RANDOM LENGTH 10 id)
set(dir "${folder}/plain-${id}")
file(MAKE_DIRECTORY "${dir}/screens")
get_filename_component(file "${exe}" NAME)
file(COPY "${exe}" DESTINATION "${dir}")
execute_process(COMMAND "${dir}/${file}" "${dir}/screens" OUTPUT_VARIABLE out COMMAND_ERROR_IS_FATAL ANY)
message(STATUS "${out}")
if(NOT out MATCHES "skin=0;")
    message(FATAL_ERROR "The resource-free editor test unexpectedly loaded external artwork")
endif()
