module;
#include <spp/macros.hpp>

export module spp.analyse.utils.fn_values;
import spp.analyse.scopes.substitution;
import spp.analyse.utils.packs;
import spp.asts.site;
import spp.asts.meta.compiler_meta_data;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, enum class ConventionTag);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct SupPrototypeExtensionAst);
use(spp::asts, struct TypeAst);

use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::fn_values {
  /// A function value match struct contains information about
  /// the function prototype, the scope it is in, the generic
  /// arguments being used, and, for a variadic function, what
  /// the function type gives its pack (as a call would).
  SPP_EXP_CLS struct FnValueMatch {
    FunctionPrototypeAst *Proto;
    Scope const *FnScope;
    scopes::GenericSubst Bindings;
    Opt<packs::GivenPack> Pack;
  };

  /// The "sup $F ext FunXXX { ... }" block an overload was
  /// lowered to, and the overload; or nullptrs.
  SPP_EXP_FUN auto FnBlockOf(
    Scope const &scope) -> Pair<SupPrototypeExtensionAst*, FunctionPrototypeAst*>;

  /// Get the actual name of a function hidden by a $type. For
  /// regular functions and methods, this is the name of the
  /// prototype the mock extends. For closures, there is no name,
  /// as a closure is an unnamed function by definition, so
  /// "nullptr". The scope returned is the parent of the overload.
  SPP_EXP_FUN auto GetFnValueName(
    TypeRef const &type) -> Pair<Shared<IdentifierAst>, Scope const*>;

  /// Whether "mock" is a named function's mock going into
  /// "func", a function type held by value: what
  /// "MatchFnValue" finds an overload for.
  SPP_EXP_FUN auto NamesFnInto(
    TypeRef const &mock, TypeRef const &func,
    Scope const &func_scope) -> bool;

  /// Given a mock function type like $Type, and a genuine
  /// functional type like FunMov[(), Void], extract the match
  /// information based on what $Type superimposes, a generic
  /// function's arguments inferred from the "func_type". Of
  /// several overloads that fit, the one a call with the
  /// function type's arguments makes ("BestRanked"), whatever
  /// order they are declared in. More than one is an ambiguity,
  /// which "InstantiateFnValue" raises: this is also asked only
  /// whether a value fits.
  SPP_EXP_FUN auto MatchFnValue(
    TypeRef const &mock, TypeRef const &func,
    Scope const &func_scope) -> Vec<FnValueMatch>;

  /// When we pass a function value into a functional type,
  /// ie "$Type" into "FunMov[(), Void]" - "codegen::CoerceToSlot"
  /// handles this at the codegen level. But if the overload
  /// it stands for is generic, it must be instantiated in
  /// the analysis engine earlier, so the overload is ready
  /// by codegen-time. Called at every slot "CoerceToSlot" is,
  /// and through a tuple or an array element by element. E52 at
  /// "at", the value, if several overloads fit alike.
  SPP_EXP_FUN auto InstantiateFnValue(
    asts::Site at, TypeRef const &value, TypeRef const &target,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Lookup for a generic instantiation of a function based
  /// on the function's "$Type" and the function "FunMov"
  /// type.
  SPP_EXP_FUN auto FindFnValue(
    TypeRef const &value, TypeRef const &target,
    ScopeManager const &sm) -> FunctionPrototypeAst*;

  /// Whether a type is a functor: a class of its own extending a
  /// function type, called by the method it has from it. A closure, a
  /// named function and a "Fun*" value are not.
  SPP_EXP_FUN auto IsFunctor(
    TypeRef const &type, Scope const &scope) -> bool;

  /// How a call through a function type holds what is called: a
  /// "FunRef" borrowed, a "FunMut" borrowed mutably, a "FunMov" taken.
  SPP_EXP_FUN auto CallConvOf(
    TypeAst const &fn_type, Scope const &scope) -> ConventionTag;

  /// The method of a functor called that way: "call_ref", "call_mut"
  /// or "call_mov".
  SPP_EXP_FUN auto CallMethodOf(
    ConventionTag conv) -> Str;

  /// The function type an expression is called indirectly
  /// through: the "Fun*" its type is or superimposes, or the
  /// one a generic constraint promised ("IndirectFnType" on
  /// its symbol); null for anything not callable. Todo: Do we
  /// want to return TypeAst here, or a TypeRef?
  SPP_EXP_FUN auto IndirectFnTypeOf(
    ExpressionAst &expr, ScopeManager &sm,
    CompilerMetaData &meta) -> Shared<const TypeAst>;
}
