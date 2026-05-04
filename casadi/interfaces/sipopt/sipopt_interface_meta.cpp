/*
 *    This file is part of CasADi.
 *
 *    CasADi -- A symbolic framework for dynamic optimization.
 *    Copyright (C) 2010-2023 Joel Andersson, Joris Gillis, Moritz Diehl,
 *                            KU Leuven. All rights reserved.
 *
 *    Released under the GNU Lesser General Public License v3+.
 */

#include <string>

#if __has_include("sipopt_interface.hpp") \
 && __has_include(<casadi/interfaces/sipopt/casadi_nlpsol_sipopt_export.h>)
#include "sipopt_interface.hpp"
#else
namespace casadi {
class SipoptInterface {
 public:
	static const std::string meta_doc;
};
}  // namespace casadi
#endif

const std::string casadi::SipoptInterface::meta_doc =
"\n"
"\n"
"\n"
"sIPOPT plugin (Camino 1 reformulado, QuantKenobi).\n"
"\n"
"Wraps Ipopt::SensApplication (contrib/sIPOPT) on top of the standard\n"
"IpoptInterface to compute parametric sensitivities (ds/dp) and\n"
"directional derivatives K^(-1) N_p (p - p0) after a successful IPOPT\n"
"solve. Sensitivity tensors are exposed via get_stats() (key prefix\n"
"'sens_' and 'dir_'). The Nlpsol input/output contract is unchanged\n"
"with respect to plugin 'ipopt'.\n"
"\n"
"This plugin inherits all options from 'ipopt' and adds:\n"
"\n"
"+----------------------+---------+--------------------------------------------+\n"
"|          Id          |  Type   |                Description                 |\n"
"+======================+=========+============================================+\n"
"| run_sens             | OT_BOOL | Run sIPOPT after a successful IPOPT solve  |\n"
"|                      |         | (default: true).                           |\n"
"+----------------------+---------+--------------------------------------------+\n"
"| n_sens_steps         | OT_INT  | Number of sensitivity steps to compute     |\n"
"|                      |         | (default: 1).                              |\n"
"+----------------------+---------+--------------------------------------------+\n"
"| compute_red_hessian  | OT_BOOL | Request reduced Hessian computation        |\n"
"|                      |         | from sIPOPT (default: false).              |\n"
"+----------------------+---------+--------------------------------------------+\n"
"| sens                 | OT_DICT | Extra sIPOPT options forwarded to the      |\n"
"|                      |         | underlying SensApplication                 |\n"
"|                      |         | (e.g. sens_boundcheck, sens_bound_eps).    |\n"
"+----------------------+---------+--------------------------------------------+\n"
"\n"
"Stats fields populated when sensitivity completes:\n"
"  sens_run_completed (bool), sens_x, sens_l, sens_zl, sens_zu,\n"
"  dir_x, dir_l, dir_zl, dir_zu.\n"
"\n"
"Reference: H. Pirnay, R. Lopez-Negrete, L.T. Biegler,\n"
"  'Optimal sensitivity based on IPOPT', Mathematical Programming\n"
"  Computation, 4(4):307-331, 2012.\n"
"\n"
"\n";
