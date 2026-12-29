module;
#include <spp/macros.hpp>

export module spp.asts.sup_prototype_extension_ast;
import spp.analyse.utils.on_demand;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.module_member_ast;
import spp.asts.sup_member_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(SupPrototypeExtensionAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct AnnotationAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct SupImplementationAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// A superimposition of a type over a type, used to "inherit"
/// a type. For example, to extend the "A" type with "B":
///
///   sup A ext B {
///       # Override any abstract or virtual methods from B here.
///   }
SPP_EXP_CLS struct spp::asts::SupPrototypeExtensionAst final : Ast, ModuleMemberAst, SupMemberAst {
  SPP_AST_KEY_FUNCTIONS(SupPrototypeExtensionAst);

  /// The annotations on the superimposition: "!cfg" compiles
  /// the whole block only for the builds it names.
  Vec<Unique<AnnotationAst>> Annotations;

  /// The "sup" keyword that starts the superimposition.
  Unique<TokenAst> TokSup;

  /// The generics available for this superimposition, used to
  /// superimpose over generic types (all generics must be used
  /// by the type being extended).
  Unique<GenericParameterGroupAst> GnParamGroup;

  /// The name of the type being extended. This type gains the
  /// superclass defined by this superimposition.
  Shared<TypeAst> Name;

  /// The "ext" keyword, indicating that an extension and a
  /// method block are being defined.
  Unique<TokenAst> TokExt;

  /// The superclass this type is being extended from. Its
  /// attributes and methods become available on the
  /// superimposed type.
  Shared<TypeAst> SuperCls;

  /// The body of the superimposition: the methods (each a
  /// FunctionPrototypeAst) being added to the type.
  Unique<SupImplementationAst> Impl;

  SupPrototypeExtensionAst(
    decltype(Annotations) &&annotations,
    decltype(TokSup) &&tok_sup,
    decltype(GnParamGroup) &&generic_param_group,
    decltype(Name) name,
    decltype(TokExt) &&tok_ext,
    decltype(SuperCls) super_class,
    decltype(Impl) &&impl);

  ~SupPrototypeExtensionAst() override;

  auto Stage1_PreProcess(Opt<Ast&> ctx) -> void override;

  auto Stage2_GenTopLvlScopes(ScopeManager &sm, CompilerMetaData &) -> void override;

  auto Stage3_GenTopLvlAliases(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage6_PreAnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage10_PreCodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  /// Check every method, type and "cmp" in the block names one on the super
  /// class to override, once: in stage 6, or before a use of the type is
  /// reported as abstract, which one overriding nothing would be the cause of
  /// ("type_members::AskOverrides"). Nothing if that has begun.
  auto AskMembers(ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// Whether that check has failed.
  SPP_ATTR_NODISCARD auto HasBadMembers() const -> bool { return _MembersPart.HasFailed(); }

  /// Check this block's place in the hierarchy as it is attached
  /// (read in "check_scope"): it does not extend its type with
  /// itself, nor with a super class ("super_scope", when it
  /// resolved) that already extends the type, at any level. Two
  /// blocks at one level extending it with the same super class
  /// are settled once all are attached
  /// ("sup_attachment::SettleMemberClashes"). Not asked of a "$"
  /// type's block, generated once per overload.
  auto CheckExtensionHierarchy(
    Opt<Scope const&> super_scope, Scope &check_scope) const -> void;

  /// The block's header, asked for by what matches it ("sup_blocks::AskHeader").
  auto AskHeader(ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  SPP_ATTR_NODISCARD auto HeaderPart() const -> analyse::utils::on_demand::DeclPart const& { return _HeaderPart; }

  /// Work out the signature of the function a "$" mock block holds, asked for
  /// at "site". Nothing for a written block, for one being worked out now, or
  /// before values can be read.
  auto AskSignature(
    Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

private:
  /// The type the block is over and its super class, and its members' types. Put off
  /// while either names a value that cannot be read yet, and asked for when the
  /// block is matched ("sup_blocks::AskHeader").
  analyse::utils::on_demand::DeclPart _HeaderPart;

  auto _LoadHeader(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// A "$" mock block's stage 6: its function's signature.
  analyse::utils::on_demand::DeclPart _SignaturePart;

  /// The check of its members against its super class ("AskMembers").
  analyse::utils::on_demand::DeclPart _MembersPart;

  auto _CheckMembers(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Stage 6: the super class, the markers it gives, and the members.
  auto _PreAnalyse(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The scope this declaration opened ("GetAstScope").
  Scope *_Scope = nullptr;

  auto _ScopeSlot() -> Scope** override;
};
