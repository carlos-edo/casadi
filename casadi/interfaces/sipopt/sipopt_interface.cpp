/*
 *    This file is part of CasADi.
 *
 *    CasADi -- A symbolic framework for dynamic optimization.
 *    Copyright (C) 2010-2023 Joel Andersson, Joris Gillis, Moritz Diehl,
 *                            KU Leuven. All rights reserved.
 *
 *    Released under the GNU Lesser General Public License v3+.
 */

#include "sipopt_interface.hpp"
#include "casadi/core/casadi_misc.hpp"

#include <IpIpoptApplication.hpp>
#include <IpRegOptions.hpp>
#include <IpJournalist.hpp>
#include <IpSmartPtr.hpp>

// sIPOPT (contrib/sIPOPT) public headers — installed under <prefix>/include/coin-or/
#include <SensApplication.hpp>
#include <SensRegOp.hpp>
#include <SensUtils.hpp>

#include <stdexcept>
#include <string>

namespace casadi {

  extern "C"
  int CASADI_NLPSOL_SIPOPT_EXPORT
  casadi_register_nlpsol_sipopt(Nlpsol::Plugin* plugin) {
    plugin->creator = SipoptInterface::creator;
    plugin->name = "sipopt";
    plugin->doc = SipoptInterface::meta_doc.c_str();
    plugin->version = CASADI_VERSION;
    plugin->options = &SipoptInterface::options_;
    plugin->deserialize = &SipoptInterface::deserialize;
    return 0;
  }

  extern "C"
  void CASADI_NLPSOL_SIPOPT_EXPORT casadi_load_nlpsol_sipopt() {
    Nlpsol::registerPlugin(casadi_register_nlpsol_sipopt);
  }

  SipoptInterface::SipoptInterface(const std::string& name, const Function& nlp)
    : IpoptInterface(name, nlp),
      n_sens_steps_(1),
      compute_red_hessian_(false),
      run_sens_(true) {
  }

  SipoptInterface::~SipoptInterface() {
    clear_mem();
  }

  const Options SipoptInterface::options_
  = {{&IpoptInterface::options_},
     {{"n_sens_steps",
       {OT_INT,
        "Number of sensitivity steps to compute (default: 1)."}},
      {"compute_red_hessian",
       {OT_BOOL,
        "If true, request reduced Hessian computation from sIPOPT (default: false)."}},
      {"run_sens",
       {OT_BOOL,
        "If true, run sIPOPT sensitivity computation after a successful IPOPT solve "
        "(default: true)."}},
      {"sens",
       {OT_DICT,
        "Extra sIPOPT-specific options forwarded to the underlying SensApplication "
        "(e.g. sens_boundcheck, sens_bound_eps, n_sens_steps)."}}
     }
  };

  void SipoptInterface::init(const Dict& opts) {
    // Strip sipopt-specific keys; everything else passes to IpoptInterface untouched.
    Dict ipopt_opts;
    for (auto&& kv : opts) {
      if (kv.first == "n_sens_steps") {
        n_sens_steps_ = kv.second.to_int();
      } else if (kv.first == "compute_red_hessian") {
        compute_red_hessian_ = kv.second;
      } else if (kv.first == "run_sens") {
        run_sens_ = kv.second;
      } else if (kv.first == "sens") {
        sens_opts_ = kv.second;
      } else {
        ipopt_opts[kv.first] = kv.second;
      }
    }

    // Inject sIPOPT options into the "ipopt" sub-dict so they reach IpoptApplication
    // through the standard SetXxxValue path used by IpoptInterface::init_mem.
    Dict ipopt_subopts;
    auto it = ipopt_opts.find("ipopt");
    if (it != ipopt_opts.end()) {
      ipopt_subopts = it->second;
    }
    if (run_sens_) {
      ipopt_subopts["run_sens"] = "yes";
      ipopt_subopts["n_sens_steps"] = n_sens_steps_;
    }
    if (compute_red_hessian_) {
      ipopt_subopts["compute_red_hessian"] = "yes";
    }
    for (auto&& kv : sens_opts_) {
      ipopt_subopts[kv.first] = kv.second;
    }
    ipopt_opts["ipopt"] = ipopt_subopts;

    IpoptInterface::init(ipopt_opts);
  }

  int SipoptInterface::init_mem(void* mem) const {
    auto m = static_cast<SipoptMemory*>(mem);
    int ret = IpoptInterface::init_mem(static_cast<IpoptMemory*>(m));
    if (ret) return ret;

    // Register sIPOPT options on the underlying IpoptApplication BEFORE Initialize
    // is exercised. IpoptInterface::init_mem already created and initialized the
    // application; we register sIPOPT options on the live RegisteredOptions so
    // SetXxxValue("run_sens","yes") does not fail later.
    auto* app_ptr = static_cast<Ipopt::SmartPtr<Ipopt::IpoptApplication>*>(m->app);
    if (app_ptr && Ipopt::IsValid(*app_ptr)) {
      try {
        Ipopt::RegisterOptions_sIPOPT((*app_ptr)->RegOptions());
      } catch (std::exception& ex) {
        casadi_warning(
          std::string("SipoptInterface::init_mem RegisterOptions_sIPOPT failed: ") + ex.what());
      }
    }

    m->n_sens_steps = n_sens_steps_;
    m->sens_run_completed = false;
    m->sens_x.clear();
    m->sens_l.clear();
    m->sens_zl.clear();
    m->sens_zu.clear();
    m->dir_x.clear();
    m->dir_l.clear();
    m->dir_zl.clear();
    m->dir_zu.clear();
    return 0;
  }

  int SipoptInterface::solve(void* mem) const {
    auto m = static_cast<SipoptMemory*>(mem);

    // Run base IPOPT solve
    int ret = IpoptInterface::solve(static_cast<IpoptMemory*>(m));
    m->sens_run_completed = false;
    if (ret) return ret;

    if (!run_sens_) return 0;
    if (!m->success) {
      // No sensitivity on failed solve
      return 0;
    }

    auto* app_ptr = static_cast<Ipopt::SmartPtr<Ipopt::IpoptApplication>*>(m->app);
    if (!app_ptr || !Ipopt::IsValid(*app_ptr)) {
      casadi_warning("SipoptInterface::solve: IpoptApplication invalid; skipping sensitivity.");
      return 0;
    }
    Ipopt::SmartPtr<Ipopt::IpoptApplication> app = *app_ptr;

    Ipopt::SmartPtr<Ipopt::SensApplication> sens_app;
    try {
      sens_app = new Ipopt::SensApplication(
          app->Jnlst(), app->Options(), app->RegOptions());
      sens_app->Initialize();
      sens_app->SetIpoptAlgorithmObjects(app, Ipopt::Solve_Succeeded);

      Ipopt::SensAlgorithmExitStatus sens_status = sens_app->Run();
      m->sens_run_completed = (sens_status == Ipopt::SOLVE_SUCCESS);

      if (m->sens_run_completed) {
        const Ipopt::Index n_sens_x = sens_app->nx();
        const Ipopt::Index n_sens_l = sens_app->nl();
        const Ipopt::Index n_sens_zl = sens_app->nzl();
        const Ipopt::Index n_sens_zu = sens_app->nzu();
        const Ipopt::Index n_p = sens_app->np();

        m->sens_x.assign(static_cast<size_t>(n_sens_x) * n_p, 0.0);
        m->sens_l.assign(static_cast<size_t>(n_sens_l) * n_p, 0.0);
        m->sens_zl.assign(static_cast<size_t>(n_sens_zl) * n_p, 0.0);
        m->sens_zu.assign(static_cast<size_t>(n_sens_zu) * n_p, 0.0);
        sens_app->GetSensitivityMatrix(
            m->sens_x.data(), m->sens_l.data(),
            m->sens_zl.data(), m->sens_zu.data());

        m->dir_x.assign(static_cast<size_t>(n_sens_x), 0.0);
        m->dir_l.assign(static_cast<size_t>(n_sens_l), 0.0);
        m->dir_zl.assign(static_cast<size_t>(n_sens_zl), 0.0);
        m->dir_zu.assign(static_cast<size_t>(n_sens_zu), 0.0);
        sens_app->GetDirectionalDerivatives(
            m->dir_x.data(), m->dir_l.data(),
            m->dir_zl.data(), m->dir_zu.data());
      }
    } catch (std::exception& ex) {
      casadi_warning(std::string("SipoptInterface::solve sensitivity failed: ") + ex.what());
      m->sens_run_completed = false;
    }
    return 0;
  }

  Dict SipoptInterface::get_stats(void* mem) const {
    auto m = static_cast<SipoptMemory*>(mem);
    Dict stats = IpoptInterface::get_stats(static_cast<IpoptMemory*>(m));
    stats["sens_run_completed"] = m->sens_run_completed;
    if (m->sens_run_completed) {
      stats["sens_x"] = m->sens_x;
      stats["sens_l"] = m->sens_l;
      stats["sens_zl"] = m->sens_zl;
      stats["sens_zu"] = m->sens_zu;
      stats["dir_x"] = m->dir_x;
      stats["dir_l"] = m->dir_l;
      stats["dir_zl"] = m->dir_zl;
      stats["dir_zu"] = m->dir_zu;
    }
    return stats;
  }

  void SipoptInterface::serialize_body(SerializingStream& s) const {
    IpoptInterface::serialize_body(s);
    s.version("SipoptInterface", 1);
    s.pack("SipoptInterface::n_sens_steps", n_sens_steps_);
    s.pack("SipoptInterface::compute_red_hessian", compute_red_hessian_);
    s.pack("SipoptInterface::run_sens", run_sens_);
    s.pack("SipoptInterface::sens_opts", sens_opts_);
  }

  SipoptInterface::SipoptInterface(DeserializingStream& s) : IpoptInterface(s) {
    s.version("SipoptInterface", 1);
    s.unpack("SipoptInterface::n_sens_steps", n_sens_steps_);
    s.unpack("SipoptInterface::compute_red_hessian", compute_red_hessian_);
    s.unpack("SipoptInterface::run_sens", run_sens_);
    s.unpack("SipoptInterface::sens_opts", sens_opts_);
  }

}  // namespace casadi
