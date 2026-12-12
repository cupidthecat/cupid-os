/**
 * @file cupidc_bundle.h
 * @brief Declare the guest compiler entry point for object bundles.
 *
 * The invocation supplies a list of source and object names. Each
 * compilation uses the supplied profile and guest syscall table.
 */

#ifndef CUPID_BOOTSTRAP_CUPIDC_BUNDLE_H
#define CUPID_BOOTSTRAP_CUPIDC_BUNDLE_H

#include "cupidc_engine.h"
#include "shared/guest/guest_job.h"

ctool_status_t cupid_guest_compile_bundle(ctool_invocation_t *invocation,
                                          const ctool_c_engine_request_t *profile,
                                          cupid_syscall_table_t *sys);

#endif
