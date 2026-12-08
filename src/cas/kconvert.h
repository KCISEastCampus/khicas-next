#ifndef KHICAS_KCONVERT_H
#define KHICAS_KCONVERT_H

#include "first.h"

namespace giac {
  extern const unary_function_ptr * const at_cart2polar;
  extern const unary_function_ptr * const at_cart2param;
  extern const unary_function_ptr * const at_polar2cart;
  extern const unary_function_ptr * const at_polar2param;
  extern const unary_function_ptr * const at_param2cart;
  extern const unary_function_ptr * const at_param2polar;
} // namespace giac

#endif
