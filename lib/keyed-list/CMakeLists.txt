# ----------------------------------------------------------------------------
# keyed-list — what the Repeaters of Tui and Wui have in common: from a model to
# rows, and which old row each new one continues. Only a header, so that the two
# modules stay independent of each other (plans/done/032-repeater-keeps-delegates.md).
# ----------------------------------------------------------------------------
add_library(keyed-list INTERFACE)
target_include_directories(keyed-list INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(keyed-list INTERFACE Qt6::Qml)
