cmake_minimum_required(VERSION 3.10.2)

# QuantKenobi sIPOPT plugin (Camino 1 reformulado).
# Builds casadi_nlpsol_sipopt as a CasADi NLP solver plugin that re-uses
# the IpoptInterface implementation and adds Ipopt::SensApplication
# (contrib/sIPOPT) post-solve sensitivity computation.

set(NLPSOL_SIPOPT_SRCS
  sipopt_interface.hpp
  sipopt_interface.cpp
  sipopt_interface_meta.cpp
)

casadi_plugin(Nlpsol sipopt ${NLPSOL_SIPOPT_SRCS})

# This plugin depends on:
#   - casadi_nlpsol_ipopt (provides IpoptInterface symbols and IpoptMemory layout)
#   - the Ipopt imported target (provides IPOPT headers and ipopt link)
#   - the sIPOPT static library (sipopt.lib) provided alongside ipopt.lib
casadi_plugin_link_libraries(Nlpsol sipopt
  casadi_nlpsol_ipopt
  ipopt
)

# Locate sipopt static lib in INSTALL_DIR/lib (custom Factory layout) or alongside
# ipopt's library directory. The Factory build (master_setup.py) installs
# sipopt.lib to ${IPOPT_LIBRARIES} parent directory.
if(SIPOPT_LIBRARIES)
  target_link_libraries(casadi_nlpsol_sipopt ${SIPOPT_LIBRARIES})
else()
  # Fallback: try to find sipopt.lib next to the ipopt import location.
  set(_SIPOPT_HINTS "")
  if(IPOPT_LIBRARIES)
    foreach(_ipopt_lib ${IPOPT_LIBRARIES})
      get_filename_component(_dir "${_ipopt_lib}" DIRECTORY)
      list(APPEND _SIPOPT_HINTS "${_dir}")
    endforeach()
  endif()
  find_library(SIPOPT_LIBRARY
    NAMES sipopt libsipopt
    HINTS ${_SIPOPT_HINTS}
    NO_DEFAULT_PATH)
  if(SIPOPT_LIBRARY)
    target_link_libraries(casadi_nlpsol_sipopt ${SIPOPT_LIBRARY})
  else()
    message(FATAL_ERROR
      "casadi_nlpsol_sipopt: sipopt static library not found. "
      "Set SIPOPT_LIBRARIES explicitly or place sipopt.lib next to ipopt.lib.")
  endif()
endif()

# Make sure SensApplication.hpp and SensRegOp.hpp are reachable. They are
# installed under <prefix>/include/coin-or/ alongside the IPOPT headers.
target_include_directories(casadi_nlpsol_sipopt
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

if(IPOPT_INCLUDE_DIRS)
  target_include_directories(casadi_nlpsol_sipopt PRIVATE ${IPOPT_INCLUDE_DIRS})
endif()
if(SIPOPT_INCLUDE_DIRS)
  target_include_directories(casadi_nlpsol_sipopt PRIVATE ${SIPOPT_INCLUDE_DIRS})
endif()

#set_property(TARGET casadi_nlpsol_sipopt PROPERTY PKG_CONFIG_REQUIRES ipopt)
