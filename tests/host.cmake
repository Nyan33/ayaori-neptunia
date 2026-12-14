# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.20)
# This CTest only opens this build's local target, never a catalog entry.
file(STRINGS "${pkg}.sha256" pin)
execute_process(COMMAND "${exe}" "${pkg}" "${pin}" COMMAND_ERROR_IS_FATAL ANY)
