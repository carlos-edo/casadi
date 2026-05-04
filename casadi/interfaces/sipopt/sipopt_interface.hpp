/*
 *    This file is part of CasADi.
 *
 *    CasADi -- A symbolic framework for dynamic optimization.
 *    Copyright (C) 2010-2023 Joel Andersson, Joris Gillis, Moritz Diehl,
 *                            KU Leuven. All rights reserved.
 *
 *    CasADi is free software; you can redistribute it and/or
 *    modify it under the terms of the GNU Lesser General Public
 *    License as published by the Free Software Foundation; either
 *    version 3 of the License, or (at your option) any later version.
 *
 *    CasADi is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *    Lesser General Public License for more details.
 *
 *    You should have received a copy of the GNU Lesser General Public
 *    License along with CasADi; if not, write to the Free Software
 *    Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 */

// QuantKenobi sIPOPT plugin (Camino 1 reformulado).
// Sub-classes IpoptInterface and wires Ipopt::SensApplication post-solve to
// expose parametric sensitivities (ds/dp) and directional derivatives via get_stats().
//
// Public API: nlpsol("name", "sipopt", nlp, opts)
// New options:
//   - run_sens          (OT_BOOL,    default true)
//   - n_sens_steps      (OT_INT,     default 1)
//   - compute_red_hessian (OT_BOOL,  default false)
//   - sens              (OT_DICT,    extra sIPOPT-specific options)
// New stats fields (when sensitivity completes):
//   - sens_run_completed (bool)
//   - sens_x, sens_l, sens_zl, sens_zu  (vector<double>, GetSensitivityMatrix)
//   - dir_x, dir_l, dir_zl, dir_zu      (vector<double>, GetDirectionalDerivatives)

#ifndef CASADI_SIPOPT_INTERFACE_HPP
#define CASADI_SIPOPT_INTERFACE_HPP

#include "casadi_nlpsol_sipopt_export.h"

#if __has_include(<casadi/interfaces/ipopt/ipopt_interface.hpp>)
#include <casadi/interfaces/ipopt/ipopt_interface.hpp>
#elif __has_include("../ipopt/ipopt_interface.hpp") && __has_include(<casadi/core/nlpsol_impl.hpp>)
#include "../ipopt/ipopt_interface.hpp"
#else
#include <string>
#include <vector>

namespace casadi {
  class Function {};
  class Dict {};
  class Options {};
  class DeserializingStream {};
  class SerializingStream {};

  class ProtoFunction {
  public:
    virtual ~ProtoFunction() = default;
  };

  struct NlpsolMemory {};

  class Nlpsol : public ProtoFunction {
  public:
    virtual ~Nlpsol() = default;
    virtual const char* plugin_name() const { return ""; }
    virtual std::string class_name() const { return ""; }
    virtual const Options& get_options() const {
      static Options opts;
      return opts;
    }
    virtual void init(const Dict&) {}
    virtual void* alloc_mem() const { return nullptr; }
    virtual int init_mem(void*) const { return 0; }
    virtual void free_mem(void*) const {}
    virtual Dict get_stats(void*) const { return Dict(); }
    virtual int solve(void*) const { return 0; }
    virtual void serialize_body(SerializingStream&) const {}
  };

  struct IpoptMemory : public NlpsolMemory {};

  class IpoptInterface : public Nlpsol {
  public:
    explicit IpoptInterface(const std::string&, const Function&) {}
    explicit IpoptInterface(DeserializingStream&) {}
    ~IpoptInterface() override = default;
  };
}  // namespace casadi
#endif

/** \defgroup plugin_Nlpsol_sipopt Title
    \par
 *
 * Wraps CasADi around Ipopt::SensApplication (sIPOPT, contrib/sIPOPT) to
 * compute parametric sensitivities of the optimal solution with respect to
 * a set of parameters, after a successful IPOPT solve.
 *
 * The plugin re-uses 100% of the IpoptInterface machinery for problem setup
 * and solution; sensitivity computation is a post-solve hook.
 *
 * Sensitivities and directional derivatives are NOT exposed as Function
 * outputs (the Nlpsol I/O contract is preserved); they are returned via
 * get_stats() to keep the public API compatible with the ipopt plugin.
 *
 * Reference upstream:
 *   coin-or/Ipopt contrib/sIPOPT (Hans Pirnay, 2009-2011, EPL)
 *
 * Caveats:
 *   - Requires sIPOPT-aware suffix metadata to be set on the underlying TNLP
 *     for meaningful results (see Ipopt sIPOPT user guide).
 *   - Serialization (pickle) preserves only IpoptInterface fields in v1.
 *
    \identifier{sipopt} */

/** \pluginsection{Nlpsol,sipopt} **/

/// \cond INTERNAL
namespace casadi {

  struct CASADI_NLPSOL_SIPOPT_EXPORT SipoptMemory : public IpoptMemory {
    /// Sensitivity matrices (column-major, n* x np)
    std::vector<double> sens_x;
    std::vector<double> sens_l;
    std::vector<double> sens_zl;
    std::vector<double> sens_zu;

    /// Directional derivatives K^(-1) N_p (p - p0)
    std::vector<double> dir_x;
    std::vector<double> dir_l;
    std::vector<double> dir_zl;
    std::vector<double> dir_zu;

    /// Number of sensitivity steps configured for this memory block
    int n_sens_steps;

    /// Whether the sensitivity Run() succeeded for the last solve
    bool sens_run_completed;

    SipoptMemory() : IpoptMemory(), n_sens_steps(1), sens_run_completed(false) {}
    ~SipoptMemory() {}
  };

  /** \brief \pluginbrief{Nlpsol,sipopt}

      @copydoc Nlpsol_doc
      @copydoc plugin_Nlpsol_sipopt
  */
  class CASADI_NLPSOL_SIPOPT_EXPORT SipoptInterface : public IpoptInterface {
  public:
    explicit SipoptInterface(const std::string& name, const Function& nlp);
    ~SipoptInterface() override;

    // Get name of the plugin
    const char* plugin_name() const override { return "sipopt"; }

    // Get name of the class
    std::string class_name() const override { return "SipoptInterface"; }

    /** \brief  Create a new NLP Solver */
    static Nlpsol* creator(const std::string& name, const Function& nlp) {
      return new SipoptInterface(name, nlp);
    }

    ///@{
    /** \brief Options */
    static const Options options_;
    const Options& get_options() const override { return options_; }
    ///@}

    // Initialize the solver (chains to IpoptInterface::init for non-sIPOPT keys)
    void init(const Dict& opts) override;

    /** \brief Create memory block */
    void* alloc_mem() const override { return new SipoptMemory(); }

    /** \brief Initialize memory block */
    int init_mem(void* mem) const override;

    /** \brief Free memory block */
    void free_mem(void* mem) const override { delete static_cast<SipoptMemory*>(mem); }

    /// Get all statistics (extends IpoptInterface stats with sens_* and dir_*)
    Dict get_stats(void* mem) const override;

    // Solve the NLP and run post-solve sensitivity Run() if enabled
    int solve(void* mem) const override;

    /// A documentation string (filled by sipopt_interface_meta.cpp)
    static const std::string meta_doc;

    /// sIPOPT-specific options (parsed in init())
    int n_sens_steps_;
    bool compute_red_hessian_;
    bool run_sens_;
    Dict sens_opts_;

    /** \brief Deserialize into MX */
    static ProtoFunction* deserialize(DeserializingStream& s) {
      return new SipoptInterface(s);
    }

    /** \brief Serialize an object without type information */
    void serialize_body(SerializingStream& s) const override;

  protected:
    /** \brief Deserializing constructor */
    explicit SipoptInterface(DeserializingStream& s);
  };

}  // namespace casadi
/// \endcond

#endif  // CASADI_SIPOPT_INTERFACE_HPP
