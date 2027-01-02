module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_mangle;
import spp.utils.types;
import std;

use(spp::asts, struct CmpStatementAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeSymbol);

namespace spp::codegen::mangle {
  /// Produce a stringification of a type's name for the LLVM system to identify
  /// uniquely. This will be unique per generic instantiation, per type.
  SPP_EXP_FUN auto MangleTypeName(TypeSymbol const &type_sym) -> Str;

  /// A scope's path: its named ancestors, outermost first, joined with "::"
  /// ("std::collections::vec"). Unique per module.
  SPP_EXP_FUN auto MangleModName(Scope const &mod_scope) -> Str;

  /// A constant's symbol: its module's path, its "sup" block's header as
  /// written (so every instantiation of a generic block shares it), then its
  /// name ("std::char::<sup Char>::whitespace").
  SPP_EXP_FUN auto MangleCmpName(
    Scope const &owner_scope, CmpStatementAst const &cmp_stmt) -> Str;

  /// A function's symbol: a readable part (its module's path, the type a
  /// method is written over, its name, and its bound generics as a backtrace
  /// shows them), then "$h" and a hash of its identity (the owner's whole
  /// type, the type its block extends, the generics and the signature), which
  /// keeps overloads apart ("main::A::h$h0123456789abcdef").
  SPP_EXP_FUN auto MangleFnName(
    Scope const &owner_scope, FunctionPrototypeAst const &fun_proto) -> Str;

  /// Produce a stringification of a closure's name for the LLVM system to
  /// identify uniquely. This will be unique per symbol storing the closure,
  /// and includes the storage's name, and "::{closure#index}".
  SPP_EXP_FUN auto MangleClosureName(
    Str const &enclosing, std::size_t index) -> Str;
}
