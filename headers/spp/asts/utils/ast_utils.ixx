module;
#include <spp/macros.hpp>

export module spp.asts.utils.ast_utils;
import spp.asts.ast;
import spp.utils.ptr;
import spp.utils.types;
import std;

namespace spp::asts {
  SPP_EXP_CLS struct AnnotationAst;
  SPP_EXP_CLS struct Ast;
  SPP_EXP_CLS struct ExpressionAst;
  SPP_EXP_CLS struct IdentifierAst;
  SPP_EXP_CLS struct LetStatementInitializedAst;
  SPP_EXP_CLS struct LocalVariableAst;
  SPP_EXP_CLS struct StatementAst;
  SPP_EXP_CLS struct TypeAst;

  /// A clone of a "T" is a "T", so an "Ast" result is a static
  /// cast; only a mixin, which is not an "Ast", needs the dynamic
  /// cross cast.
  template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto CloneAs(Ast *clone) -> T* {
    if constexpr (std::derived_from<T, Ast>) { return static_cast<T*>(clone); }
    else { return dynamic_cast<T*>(clone); }
  }

  /// "ast.Clone()", standing for "ast" ("Ast::StandFor").
  template <typename A>
  SPP_ATTR_ALWAYS_INLINE
  inline auto CloneFor(A const &ast) -> Ast* {
    auto clone = ast.Clone();
    clone->StandFor(ast);
    return clone.release();
  }

  /// A shared clone of "ast" as a "T": its one-allocation
  /// "CloneShared" where it has one, else its "Clone" wrapped as a
  /// "Shared<T>", which sets an "enable_shared_from_this" base of "T".
  template <typename T, typename A>
  SPP_ATTR_ALWAYS_INLINE
  inline auto CloneSharedOf(A const &ast) -> Shared<T> {
    if (auto clone = ast.CloneShared(); clone != nullptr) {
      clone->StandFor(ast);
      if constexpr (std::derived_from<T, Ast>) { return static_shared_cast<T>(std::move(clone)); }
      else { return dynamic_shared_case<T>(std::move(clone)); }
    }
    return Shared<T>(CloneAs<T>(CloneFor(ast)));
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstClone(Unique<T> const &ast) -> Unique<std::remove_cvref_t<T>> {
    if (ast == nullptr) { return nullptr; }
    using ResultT = std::remove_cvref_t<T>;
    return Unique<ResultT>(CloneAs<ResultT>(CloneFor(*ast)));
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstClone(Shared<T> const &ast) -> Unique<std::remove_cvref_t<T>> {
    if (ast == nullptr) { return nullptr; }
    using ResultT = std::remove_cvref_t<T>;
    return Unique<ResultT>(CloneAs<ResultT>(CloneFor(*ast)));
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstClone(T *ast) -> Unique<std::remove_cvref_t<T>> {
    if (ast == nullptr) { return nullptr; }
    using ResultT = std::remove_cvref_t<T>;
    return Unique<ResultT>(CloneAs<ResultT>(CloneFor(*ast)));
  }

  /// A second occurrence of "ast" in one body, to be analysed for
  /// itself: a clone that, at every depth, is a node of its own.
  SPP_EXP_FUN template <typename T>
  auto AstDuplicate(T const &ast) -> Unique<T> {
    const auto _duplicate = DuplicateGuard();
    return AstClone(&ast);
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstCloneShared(Shared<T> const &ast) -> Shared<std::remove_cvref_t<T>> {
    if (ast == nullptr) { return nullptr; }
    using ResultT = std::remove_cvref_t<T>;
    return CloneSharedOf<ResultT>(*ast);
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstCloneShared(T *ast) -> Shared<std::remove_cvref_t<T>> {
    if (ast == nullptr) { return nullptr; }
    using ResultT = std::remove_cvref_t<T>;
    return CloneSharedOf<ResultT>(*ast);
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstCloneVec(Vec<T*> const &asts) -> Vec<Unique<T>> {
    Vec<Unique<T>> cloned_asts;
    cloned_asts.reserve(asts.size());
    for (auto const *x : asts) {
      cloned_asts.emplace_back(AstClone(x));
    }
    return cloned_asts;
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstCloneVec(Vec<Unique<T>> const &asts) -> Vec<Unique<T>> {
    Vec<Unique<T>> cloned_asts;
    cloned_asts.reserve(asts.size());
    for (auto const &x : asts) {
      cloned_asts.emplace_back(AstClone(x));
    }
    return cloned_asts;
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstCloneVec(Vec<Shared<T>> const &asts) -> Vec<Unique<T>> {
    Vec<Unique<T>> cloned_asts;
    cloned_asts.reserve(asts.size());
    for (auto const &x : asts) {
      cloned_asts.emplace_back(AstClone(x));
    }
    return cloned_asts;
  }

  SPP_EXP_FUN template <typename T>
  SPP_ATTR_ALWAYS_INLINE
  inline auto AstCloneVecShared(Vec<Shared<T>> const &asts) -> Vec<Shared<T>> {
    Vec<Shared<T>> cloned_asts;
    cloned_asts.reserve(asts.size());
    for (auto const &x : asts) {
      cloned_asts.emplace_back(x);
    }
    return cloned_asts;
  }

  SPP_EXP_FUN auto AstNameOrNull(Ast &ast) -> Shared<TypeAst>;

  SPP_EXP_FUN auto AstName(Ast &ast) -> Shared<TypeAst>;

  SPP_EXP_FUN auto AstBody(Opt<Ast&> ast) -> Vec<Ast*>;

  /// The members a module, "sup" or "sup ext" body owns, to add to
  /// or take from (pre-processing turns a function into a mock "sup").
  SPP_EXP_FUN auto AstMembers(Ast &ast) -> Vec<Unique<Ast>>&;

  /// The annotations a declaration carries, null if it is none
  /// that can. A "use" moves its own to what it is converted to.
  SPP_EXP_FUN auto AstAnnotations(Ast &ast) -> Vec<Unique<AnnotationAst>>*;

  /// Check if an expression is a postfix expression whose operator is a runtime
  /// member access. For example, "a.b" is.
  SPP_EXP_FUN auto IsRuntimeMemberAccess(Ast const &ast) -> bool;

  /// Check if an expression is a postfix expression whose operator is a static
  /// member access. For example, "Type::b" is.
  SPP_EXP_FUN auto IsStaticMemberAccess(Ast const &ast) -> bool;

  /// Check if an expression is a postfix expression whose operator is a deref
  /// operation. For example, "a@" is.
  SPP_EXP_FUN auto IsDeref(Ast const &ast) -> bool;

  /// The expression inside any parentheses around "ast": "(x)" is the place
  /// "x", the same storage (code generation reads it straight from "x").
  SPP_EXP_FUN auto Unparenthesised(Ast const &ast) -> Ast const*;

  /// Check if an expression is a postfix expression whose operator is a
  /// function call. For example, "a()" is.
  SPP_EXP_FUN auto IsFuncCall(Ast const &ast) -> bool;

  /**
   * Bind an expression to a fresh local. @code let $uid = <expr>@endcode is appended to the prelude, and the expression
   * is replaced where it was by the local's name, so whatever held it now reads the local instead.
   * @param[in,out] slot The expression to bind, replaced by the local's name.
   * @param[in,out] prelude The statements the binding is appended to.
   * @param[in] pos The position given to the generated names.
   * @return A second copy of the local's name, for a capture list or similar.
   */
  SPP_EXP_FUN auto BindLocal(
    Unique<ExpressionAst> &slot,
    Vec<Unique<StatementAst>> &prelude,
    std::size_t pos)
    -> Unique<IdentifierAst>;

  /// "let [mut] <name> = <value>": a local as a lowering makes one, the
  /// "mut" token placed at the name.
  SPP_EXP_FUN auto MakeLet(
    Shared<IdentifierAst> name, Unique<ExpressionAst> &&value, bool is_mut = false)
    -> Unique<LetStatementInitializedAst>;

  /// "let <var> = <value>", for a variable made already: a pattern, or
  /// a name with a "mut" of its own.
  SPP_EXP_FUN auto MakeLet(
    Unique<LocalVariableAst> &&var, Unique<ExpressionAst> &&value)
    -> Unique<LetStatementInitializedAst>;
}
