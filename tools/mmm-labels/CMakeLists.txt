# SPDX-License-Identifier: GPL-3.0-or-later
# CLI for generating MiniDisc label PDFs/test sheets and printing at 100% scale via CUPS `lp`.
qt_add_executable(mmm-labels main.cpp)
target_link_libraries(mmm-labels PRIVATE mmm_labelrender mmm_core Qt6::Gui mmm_build_flags)
mmm_add_sanitizer_defaults(mmm-labels)
