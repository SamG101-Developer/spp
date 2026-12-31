module;
#include <spp/macros.hpp>

export module spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.ast_kind_range;
import spp.asts.mixins.compiler_stages;
import spp.utils.types;
import llvm;
import std;

use_common(Ast);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);

GCC_BUGZILLA_127346_FORWARD_DECL_GLOBAL_FRAGMENT
use(spp::asts, struct DuplicateGuard);
use(spp::asts::meta, struct CompilerMetaData);
use(spp::codegen, struct LlvmCtx);

namespace spp::asts {
  /// Which node of the program an ast is ("Ast::GetNodeId").
  SPP_EXP_CLS using NodeId = std::uint32_t;
}

/// The base ast for all ast nodes in the tree, using the compiler stages as the
/// method stage basis. Provides ast position, clone, casting, stringification,
/// etc.
GCC_BUGZILLA_127341_VTABLE_TYPEINFO_MISSING
SPP_EXP_CLS struct spp::asts::Ast : mixins::CompilerStages {
  SPP_GCC_VTABLE_FIX_BASE
  ~Ast() override;

  /// The starting position in the source code that this ast covers. Typically,
  /// recurses to the first field's start position, until we get to a token,
  /// identifier or type identifier ast, that store a raw position.
  SPP_ATTR_NODISCARD virtual auto PosStart() const -> std::size_t = 0;

  /// The ending position in the source code that this ast covers. Typically,
  /// recurses to the last field's end position, until we get to a token,
  /// identifier or type identifier ast, that store a raw position and size.
  SPP_ATTR_NODISCARD virtual auto PosEnd() const -> std::size_t = 0;

  /// The size of an ast - usually the difference between the pos end and start
  /// - how many tokens the error formatter will span.
  SPP_ATTR_NODISCARD auto Size() const -> std::size_t;

  /// A copy of the ast and all under it, with what analysis has left on them
  /// that another body reads. A module, a "sup" block and a function with its
  /// body are never copied (an instance is a "CloneSignature"), so have none:
  /// it is an internal error to ask.
  SPP_ATTR_NODISCARD virtual auto Clone() const -> Unique<Ast>;

  /// "Clone", owned shared, with the ast and its count in one allocation; null
  /// for an ast that does not override it, which "AstCloneShared" then clones
  /// and wraps as the type it is asked for.
  SPP_ATTR_NODISCARD virtual auto CloneShared() const -> Shared<Ast>;

  /// The source this ast is, written out again: it parses back to the same ast
  /// ("test_ast_to_string.cpp"). An error quotes it, a symbol is named by it,
  /// and a comp value with no other key is known by it ("RecordedOpaque"), so
  /// it leaves nothing out. A top-level declaration is never printed whole, so
  /// only says that it is one.
  SPP_ATTR_NODISCARD virtual auto ToString() const -> Str;

  /// An overridable hashing mechanism, implemented over the identifier and type
  /// identifier asts.
  SPP_ATTR_NODISCARD virtual auto AnkerlHash() const -> std::size_t;

  /// Which concrete ast class this node is. This is used to bypass RTTI dynamic
  /// casting checks; see "To", "As" and "AstAs".
  SPP_ATTR_NODISCARD virtual auto Kind() const noexcept -> AstKind = 0;

  /// The ast this one only refers to ("OperandRefAst"), which "To"
  /// looks through to; null for any other.
  SPP_ATTR_NODISCARD virtual auto Referred() const -> Ast*;

  /// This node's value at compile time, put into "meta->CompTimeResult": for a
  /// "cmp" statement's value, a comp generic argument or array size, or a "cmp"
  /// function's body as a call runs it. As the stages, it goes to what the node
  /// was lowered to. Unlike what else is queried (a "DeclPart"), nothing is
  /// kept: it is worked out each time, a loop's body once per turn. A
  /// constant's value is kept by "CmpStatementAst::QueryValue".
  virtual auto QueryCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The RTTI-bypassed casting check, to convert a node into a derived type if
  /// possible, and otherwise nullptr. Uses the "Kind" and a static cast, with a
  /// rare dynamic cast fallback for cross casting with mixins.
  template <typename T>
  auto To() -> T* {
    if constexpr (AstKindRange<T>::Known) {
      auto *self = this;
      SPP_OPAQUE_PTR(self);
      if (self == nullptr) { return nullptr; }

      const auto kind = self->Kind();
      if (kind >= AstKindRange<T>::First and kind <= AstKindRange<T>::Last) { return static_cast<T*>(self); }
      return kind == AstKind::kOperandRefAst ? self->Referred()->template To<T>() : nullptr;
    }
    else {
      return dynamic_cast<T*>(this);
    }
  }

  /// A const pointer version of the normal "To" cast conversion, just adding
  /// the "const" tag to each pointer being cast through.
  template <typename T>
  auto To() const -> T const* {
    if constexpr (AstKindRange<T>::Known) {
      auto *self = this;
      SPP_OPAQUE_PTR(self);
      if (self == nullptr) { return nullptr; }

      const auto kind = self->Kind();
      if (kind >= AstKindRange<T>::First and kind <= AstKindRange<T>::Last) { return static_cast<T const*>(self); }
      return kind == AstKind::kOperandRefAst ? self->Referred()->template To<T>() : nullptr;
    }
    else {
      return dynamic_cast<T const*>(this);
    }
  }

  /// The cast for a node that must be a "T", working like "To" plus an internal
  /// compiler error at the calling site when ona  cast failure.
  template <typename T>
  auto As(std::source_location raised_at = std::source_location::current()) -> T* {
    auto *self = this;
    SPP_OPAQUE_PTR(self);
    const auto out = self->template To<T>();
    if (out == nullptr) { _AsFailed(FromPtr(self), raised_at); }
    return out;
  }

  /// A const pointer version of the "As" cast.
  template <typename T>
  auto As(std::source_location raised_at = std::source_location::current()) const -> T const* {
    auto *self = this;
    SPP_OPAQUE_PTR(self);
    const auto out = self->template To<T>();
    if (out == nullptr) { _AsFailed(FromPtr(self), raised_at); }
    return out;
  }

  /// The default behaviour is to bind the context into this ast's "_Ctx" field.
  /// This is then used in future compiler stage steps.
  auto PreProcess(Opt<Ast&> ctx) -> void override;

  /// The stages after analysis go to what the node was lowered to
  /// ("BodyFacts::Lowered"), if it was: a node written as another is
  /// lowered in analysis, and overrides none of them.
  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  /// Getter over the internal context from pre-processing.
  SPP_ATTR_NODISCARD auto GetAstCtx() const -> Ast*;

  /// The scope a declaration opened, or was given (an instantiation's). Null for
  /// any other ast, whose scope is found from where it is written
  /// ("ScopeManager::ScopeOf").
  SPP_ATTR_NODISCARD auto GetAstScope() const -> Scope*;

  /// Which node this is. A clone that stands for its original
  /// ("AstClone") has the original's; one that is a second
  /// occurrence of it ("AstDuplicate") has its own.
  SPP_ATTR_NODISCARD auto GetNodeId() const -> NodeId;

  /// Make this, a clone of "original", stand for it: the same
  /// node, with a declaration's scope. Not while an "AstDuplicate"
  /// is cloning.
  auto StandFor(Ast const &original) -> void;

  /// Setter for the internal context from pre-processing.
  auto SetAstCtx(Opt<Ast&> ctx) -> void;

  /// Setter for a declaration's scope; any other ast keeps none.
  auto SetAstScope(Scope &scope) -> void;

protected:
  /// The internal context from pre-processing.
  Ast *_Ctx = nullptr;

  /// Where a declaration keeps its scope ("GetAstScope"): null for any other ast.
  virtual auto _ScopeSlot() -> Scope**;

private:
  /// Which node this is ("GetNodeId").
  NodeId _NodeId;

protected:
  /// Creating a raw Ast isn't allowed, but to be created from its base classes,
  /// the constructor is marked as "protected".
  explicit Ast();

private:
  /// The internal compiler error for an "As" cast that failed: "self" is not
  /// the kind its site assumed, or is nullptr.
  SPP_ATTR_COLD SPP_ATTR_NORETURN static auto _AsFailed(
    Opt<Ast const&> self, std::source_location raised_at) -> void;
};

namespace spp::asts {
  /// A null-safe version of "To", checking if the inputted pointer is nullptr
  /// before trying to use the "To" cast. Only needed when we are potentially
  /// considering a nullptr ast.
  SPP_EXP_FUN template <typename T, typename U>
  auto AstAs(U *const ast) -> decltype(ast->template To<T>()) {
    return ast != nullptr ? ast->template To<T>() : nullptr;
  }
}

/// While one lives, a clone is a second occurrence of its original,
/// at every depth ("AstDuplicate").
SPP_EXP_CLS struct spp::asts::DuplicateGuard {
  DuplicateGuard();
  ~DuplicateGuard();
  DuplicateGuard(DuplicateGuard const &) = delete;
  auto operator=(DuplicateGuard const &) -> DuplicateGuard& = delete;

private:
  bool _Outer;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::Ast)
