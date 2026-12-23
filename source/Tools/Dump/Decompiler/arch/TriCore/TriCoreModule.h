//
// Created by aya on 3/4/23.
//

#ifndef CAPSTONE_TRICODEMODULE_H
#define CAPSTONE_TRICODEMODULE_H

#ifdef __cplusplus
extern "C" {
#endif

cs_err TRICORE_global_init(cs_struct *ud);
cs_err TRICORE_option(cs_struct *handle, cs_opt_type type, size_t value);

#ifdef __cplusplus
}
#endif

#endif // CAPSTONE_TRICODEMODULE_H
