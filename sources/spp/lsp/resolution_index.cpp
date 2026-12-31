module;
#include <spp/macros.hpp>

module spp.lsp.resolution_index;
import spp.analyse.errors.semantic_error;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.fn_signatures;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.visibility_utils;
import spp.asts.ast;
import spp.asts.class_prototype_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_keyword_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.module_prototype_ast;
import spp.asts.object_initializer_argument_keyword_ast;
import spp.asts.sup_implementation_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.asts.utils.visibility;
import spp.utils.error_formatter;
import spp.utils.files;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, NamespaceSymbol);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeKind);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, AstAs);
use_alias(spp::asts, FunctionCallArgumentGroupAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, ModulePrototypeAst);
use_alias(spp::asts, ObjectInitializerArgumentKeywordAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, TypeDepth);
use_alias(spp::utils::errors, ErrorFormatter);
use_alias(spp::utils::errors, SourceSpan);

namespace spp::lsp::resolution_index {
  namespace {
    /// Which uses are worth keeping. Not named "Scope": that
    /// is the analyser's own, and this file uses both.
    enum class Kept { None, Files, Project };

    /// The state is the master collection of indexed values.
    struct State {
      Kept Where = Kept::None;
      Vec<Str> Files;

      /// How a dependency's file starts, for the project's indexing. Read on
      /// first use, in the directory the compile runs in.
      Str VcsPrefix;

      /// The entries provide the "hover" and "goto"-navigation
      /// data. They store the span encompassing the definition,
      /// against where it was used, and additional metadata.
      Vec<ResolvedName> Entries;
      Set<Str> Seen;

      /// Each type or namespace reached, proving data for the
      /// completion menu after "." or "::". Visibility filtered.
      Vec<MemberList> Members;
      Set<Str> SeenOwners;

      Vec<Signature> Signatures;
      Set<Str> SeenCalls;

      Vec<NamesInScope> Scopes;
      Set<Str> SeenScopes;

      Vec<CompTimeValue> Values;
      Set<Str> SeenValues;

      Vec<InactiveRegion> Inactive;

      Vec<OverridableList> Overridables;
      Set<Str> SeenExtensions;
    };
  }

  /// Singleton instance to the static state for the current
  /// compilation / indexing.
  static auto Current() -> State&;

  /// How a function can be called, one entry per overload: its parameters and what it gives back.
  ///
  /// A method is a mock constant, and the overloads are the "sup $M ext FunXxx { fun m(..) }" blocks superimposed
  /// over that mock - the same blocks a call is resolved against.
  static auto SignaturesOf(
    VariableSymbol const &sym, Scope const &scope) -> Vec<Str>;

  /// The stringification of the symbol's representation; is
  /// this a "function" or an "attribute" etc, for the IDEA
  /// plugin to specify.
  static auto KindOf(
    VariableSymbol const &sym) -> Str;

  /// The type of what a variable symbol declares, as text; empty if it has
  /// none yet.
  static auto TypeNameOf(
    VariableSymbol const &sym) -> Str;

  /// Convert the namespace symbol into the stringified namespace
  /// path joined with "::".
  static auto NamespacePathOf(
    NamespaceSymbol const &sym)
    -> Str;

  /// The formatter of the file "ast" was parsed from, or for one
  /// no file holds, the scope's.
  static auto FormatterOf(
    Opt<Ast const&> ast, Scope const &scope) -> ErrorFormatter*;

  /// The whole of what an ast covers, across however many lines:
  /// a region, rather than the place a quote would underline.
  /// Uses a start and end position rather than the ast.
  static auto RegionOf(
    Opt<Ast const&> ast, Scope const &scope) -> SourceSpan;

  /// Same as the region span, but using the ast rather than the
  /// positions.
  static auto SpanOf(
    Opt<Ast const&> ast, Scope const &scope) -> SourceSpan;

  /// Where a type was declared. A "use" import is walked through to what it imported, because nobody wants to land
  /// on the import; a "type" statement is not, because the alias is the thing that was named.
  static auto DefinitionOfType(
    TypeSymbol const &sym) -> SourceSpan;

  /// Whether a type name is writable by the user or not. This
  /// filters out compiler-generated function mock $Types, and
  /// has a flag to determine whether to allow generics or not.
  static auto IsWritableTypeName(
    TypeSymbol const &sym,
    const bool generics)
    -> bool;

  /// Whether a variable name is writable by the user or not.
  /// This filters out compiler-generated variable names like
  /// $xyz that are used in preprocessing / ast manipulation.
  static auto IsWritableVarName(
    VariableSymbol const &sym)
    -> bool;

  /// The uniform key creation function the the "seen" tables.
  /// The joining character is a character that no variable or
  /// type name will ever contain. The first part is the "kind",
  /// followed by the uniquely identifying information.
  template <typename... Parts>
  static auto KeyOf(Parts const &... parts) -> Str;

  /// The wrapper to generate a key from span information. Pull
  /// the attributes off of the span, and pass them into the
  /// general key creation method.
  static auto KeyOfSpan(Str const &what, SourceSpan const &span) -> Str;

  /// A method written in a "sup" block: a prototype, or the
  /// "sup $m ext FunXxx" block a method is lowered into.
  static auto SupMemberAsMethod(
    Ast const &member) -> FunctionPrototypeAst const*;

  /// A method's header as it would be written to override it:
  /// "fun name[T](&self, x: S32) -> Ret", without annotations or
  /// a body.
  static auto PrototypeOf(
    FunctionPrototypeAst const &proto) -> Str;

  /// Whether the analysis is at the stage where filling out
  /// completion lists is actually correct. Sup scope handling,
  /// visibility, etc, must have all been processed.
  static auto WantsMembersYet(CompilerMetaData const &meta) -> bool;

  /// Everything one type holds, its super types included - the
  /// same set a member access is resolved against, which is
  /// what makes the list an editor offers the list that would
  /// actually work.
  static auto MembersOfTypeScope(
    Scope const &type_scope, ScopeManager const &sm,
    CompilerMetaData const &meta) -> Vec<Member>;

  /// Everything one namespace holds - the same set a member
  /// access is resolved against, which is what makes the
  /// list an editor offers the list that would actually work.
  static auto MembersOfNamespaceScope(
    Scope const &ns_scope, ScopeManager const &sm,
    CompilerMetaData const &meta) -> Vec<Member>;

  /// Keep what a name resolved to, dropping it when it is not
  /// in a file being indexed. Every other recorder ends here.
  static auto Record(ResolvedName &&entry) -> void;

  /// Keep what a call resolved to, so that the names between its
  /// brackets can be offered.
  static auto RecordSignature(
    Ast const &arguments, ScopeManager const &sm, CompilerMetaData const &,
    Str name, Vec<Member> params) -> void;

  /// Get a list of the members of the type, push it into the
  /// state's members. Scope check for to prevent duplication.
  static auto RecordTypeMembers(
    Str owner, Scope const &type_scope, ScopeManager const &sm,
    CompilerMetaData const &meta) -> void;

  /// Get a list of the members of the namespaces, push it into
  /// the state's members. Scope check for to prevent duplication.
  static auto RecordNamespaceMembers(
    Str owner, Scope const &ns_scope, ScopeManager const &sm,
    CompilerMetaData const &meta) -> void;

  /// Keep the use of a namespace - the "std", "mem" and "ops" of
  /// "std::mem::ops::mem_cmp". A namespace is a folder or a file
  /// rather than a declaration, so navigate to the representing
  /// file.
  static auto RecordNamespace(
    Ast const &use, ScopeManager const &sm, CompilerMetaData const &meta,
    Opt<NamespaceSymbol const&> sym_ptr) -> void;
}

auto spp::lsp::resolution_index::Current() -> State& {
  static auto state = State();
  return state;
}

auto spp::lsp::resolution_index::SignaturesOf(
  VariableSymbol const &sym, Scope const &scope) -> Vec<Str> {
  auto signatures = Vec<Str>();
  if (sym.Type == nullptr) { return signatures; }

  // Get the mock function type for the function symbol. This
  // will take the function "func" and get "$func". This holds
  // the overloads via the sup scopes.
  const auto mock = scope.FindTypeSymbol(FromPtr(sym.Type.get()));
  if (mock == nullptr or mock->LinkedScope == nullptr) { return signatures; }

  for (const auto overload : mock->LinkedScope->GetDirectSupScopes()) {
    // Get the "sup-ext" asts, which are the superimpositions
    // of the "FunXXX" family of types. Extract the function
    // prototype from the "sup-ext".
    const auto ext = AstAs<SupPrototypeExtensionAst>(overload->AstNode);
    if (ext == nullptr) { continue; }
    const auto body = AstBody(FromPtr(ext));
    const auto proto = not body.empty() ? body[0]->To<FunctionPrototypeAst>() : nullptr;
    if (proto == nullptr or proto->FnParamGroup == nullptr or proto->ReturnType.Written == nullptr) { continue; }

    signatures.emplace_back(proto->FnParamGroup->ToString() + " -> " + proto->ReturnType.Get()->ToString());
  }
  return signatures;
}

auto spp::lsp::resolution_index::KindOf(
  VariableSymbol const &sym) -> Str {
  switch (sym.Kind) {
    case VariableKind::FnMock: return "function";
    case VariableKind::Attribute: return "attribute";
    case VariableKind::Constant: return "constant";
    case VariableKind::GnCompParam:
    case VariableKind::GnCompArg: return "generic";
    default: return "variable";
  }
}

auto spp::lsp::resolution_index::TypeNameOf(
  VariableSymbol const &sym) -> Str {
  // A module function's is named in full once it is asked for.
  if (sym.Kind == VariableKind::FnMock) { sym.QueryType(); }
  return sym.Type != nullptr ? sym.Type->ToString() : Str();
}

auto spp::lsp::resolution_index::NamespacePathOf(
  NamespaceSymbol const &sym)
  -> Str {
  // The namespace and the ones it is in, outermost first, joined with "::".
  auto path = Str();
  for (auto const *const ns : sym.LinkedScope->NsPath()) { path += (path.empty() ? "" : "::") + ns->Val; }
  return path;
}

auto spp::lsp::resolution_index::FormatterOf(
  Opt<Ast const&> ast, Scope const &scope) -> ErrorFormatter* {
  const auto owner = ErrorFormatter::Owning(ast);
  return owner != nullptr ? owner : scope.GetErrorFormatter();
}

auto spp::lsp::resolution_index::RegionOf(
  Opt<Ast const&> ast, Scope const &scope) -> SourceSpan {
  // Create a span over the ast, using the error formatter of
  // the file it was parsed from (else the scope's).
  const auto formatter = FormatterOf(ast, scope);
  if (not ast.has_value() or formatter == nullptr or ast->PosStart() == 0) { return {}; }
  return formatter->SpanAcross(ast->PosStart(), ast->PosEnd());
}

auto spp::lsp::resolution_index::SpanOf(
  Opt<Ast const&> ast, Scope const &scope) -> SourceSpan {
  // Create a span over the ast, using the error formatter of
  // the file it was parsed from (else the scope's).
  const auto formatter = FormatterOf(ast, scope);
  if (not ast.has_value() or formatter == nullptr) { return {}; }
  return formatter->SpanOfAst(ast);
}

auto spp::lsp::resolution_index::DefinitionOfType(
  TypeSymbol const &sym) -> SourceSpan {
  const auto target = sym.UseTarget();

  // The definition requires a different ast and scope depending
  // on whether an alias is being used or not.
  if (target->Alias != nullptr
    and not target->Alias->IsFromUseStmt
    and target->Alias->Stmt != nullptr
    and target->Alias->WrittenIn != nullptr) {
    return SpanOf(FromPtr(target->Alias->Stmt->NewType.get()), *target->Alias->WrittenIn);
  }
  if (sym.Type != nullptr and sym.Type->GetAstScope() != nullptr) {
    return SpanOf(FromPtr(sym.Type->Name.get()), *sym.Type->GetAstScope());
  }
  if (sym.ScopeDefinedIn != nullptr) {
    return SpanOf(FromPtr(sym.Name.get()), *sym.ScopeDefinedIn);
  }
  return {};
}

auto spp::lsp::resolution_index::IsWritableTypeName(
  TypeSymbol const &sym,
  const bool generics)
  -> bool {
  // Check the flags on the symbol, the generic state vs
  // whether generics are allowed, and the symbol kind.
  if (sym.Name == nullptr or sym.InstanceOf != nullptr or sym.IsMock() or sym.IsSelf()) { return false; }
  if (sym.IsGn()) { return generics; }
  return sym.Kind == TypeKind::Cls or sym.Kind == TypeKind::Alias;
}

auto spp::lsp::resolution_index::IsWritableVarName(
  VariableSymbol const &sym)
  -> bool {
  // Every "$" variable is declared "Temporary".
  return sym.Name != nullptr and sym.Kind != VariableKind::Temporary;
}

template <typename... Parts>
auto spp::lsp::resolution_index::KeyOf(Parts const &... parts) -> Str {
  auto key = Str();
  ((key += std::format("{}", parts), key += '|'), ...);
  return key;
}

auto spp::lsp::resolution_index::KeyOfSpan(Str const &what, SourceSpan const &span) -> Str {
  return KeyOf(what, span.File, span.StartLine, span.StartCol, span.EndLine, span.EndCol);
}

auto spp::lsp::resolution_index::SupMemberAsMethod(
  Ast const &member) -> FunctionPrototypeAst const* {
  if (const auto fn = member.To<FunctionPrototypeAst>()) { return fn; }
  if (const auto ext = member.To<SupPrototypeExtensionAst>(); ext != nullptr and ext->Impl != nullptr) {
    const auto final_member = ext->Impl->FinalMember();
    return final_member != nullptr ? final_member->To<FunctionPrototypeAst>() : nullptr;
  }
  return nullptr;
}

auto spp::lsp::resolution_index::PrototypeOf(
  FunctionPrototypeAst const &proto) -> Str {
  auto out = Str();
  if (proto.TokCmp != nullptr) { out += proto.TokCmp->ToString() + " "; }
  out += proto.TokFun->ToString() + " " + proto.Name->ToString();
  if (proto.GnParamGroup != nullptr) { out += proto.GnParamGroup->ToString(); }
  if (proto.FnParamGroup != nullptr) { out += proto.FnParamGroup->ToString(); }
  if (proto.ReturnType.Written != nullptr) { out += " -> " + proto.ReturnType.Get()->ToString(); }
  return out;
}

auto spp::lsp::resolution_index::WantsMembersYet(CompilerMetaData const &meta) -> bool {
  // In a body, not a signature, which holds values back: a list is
  // recorded once, so not before it can be whole.
  return meta.Depth == TypeDepth::kCheck and analyse::utils::comp_generics::CanReadValues();
}

auto spp::lsp::resolution_index::MembersOfTypeScope(
  Scope const &type_scope, ScopeManager const &sm,
  CompilerMetaData const &meta) -> Vec<Member> {
  auto members = Vec<Member>();
  auto seen = Set<Str>();

  // Iterate through all the variable symbols on the type,
  // which are reachable like "Type::constant" and also
  // "Type::method()".
  for (const auto sym : type_scope.GetAllVarSymbols(true, true)) {
    if (sym == nullptr or not IsWritableVarName(*sym)) { continue; }
    if (not analyse::utils::visibility_utils::IsTypeMemberVisible(*sym, type_scope, sm, meta)) { continue; }

    auto name = sym->Name->ToString();
    auto key = KeyOf("var", name, sym->Type != nullptr ? sym->Type->ToString() : Str());
    if (not seen.insert(std::move(key)).second) { continue; }

    members.emplace_back(Member{
      .Name = std::move(name),
      .Kind = KindOf(*sym),
      .Type = sym->Type != nullptr ? sym->Type->ToString() : Str(),
      .Definition = sym->ScopeDefinedIn != nullptr ? SpanOf(FromPtr(sym->Name.get()), *sym->ScopeDefinedIn) : SourceSpan(),
      .Signatures = SignaturesOf(*sym, type_scope),
      .Visibility = Str(analyse::utils::visibility_utils::VisibilityName(sym->GetVisibility()))
    });
  }

  // Iterate through all the type symbols on the type, which
  // are reachable like "Type::Inner", defined on the sup
  // blocks.
  for (auto const *sym : type_scope.GetAllTypeSymbols(true, true)) {
    if (sym == nullptr or not IsWritableTypeName(*sym, false)) { continue; }
    if (not analyse::utils::visibility_utils::IsTypeTypeVisible(*sym, type_scope, sm, meta)) { continue; }

    auto name = sym->Name->ToString();
    auto key = KeyOf("type", name);
    if (not seen.insert(std::move(key)).second) { continue; }

    members.emplace_back(Member{
      .Name = std::move(name),
      .Kind = "type",
      .Type = Str(),
      .Definition = DefinitionOfType(*sym),
      .Visibility = Str(analyse::utils::visibility_utils::VisibilityName(sym->GetVisibility()))
    });
  }
  return members;
}

auto spp::lsp::resolution_index::MembersOfNamespaceScope(
  Scope const &ns_scope, ScopeManager const &sm,
  CompilerMetaData const &meta) -> Vec<Member> {
  auto members = Vec<Member>();
  auto seen = Set<Str>();

  // Iterate through all the variable symbols on the namespace,
  // which are reachable like "namespace::constant" and also
  // "namespace::inner::constant".
  for (const auto sym : ns_scope.GetAllVarSymbols(true, false)) {
    if (sym == nullptr or not IsWritableVarName(*sym)) { continue; }
    const auto definition_scope = sym->ScopeDefinedIn != nullptr ? sym->ScopeDefinedIn : &ns_scope;
    if (not analyse::utils::visibility_utils::IsModuleMemberVisible(*sym, *definition_scope, sm, meta)) {
      continue;
    }

    auto const &target = *sym->UseTarget();
    auto name = sym->Name->ToString();
    auto key = KeyOf("var", name, TypeNameOf(target));
    if (not seen.insert(std::move(key)).second) { continue; }

    members.emplace_back(Member{
      .Name = std::move(name),
      .Kind = KindOf(target),
      .Type = TypeNameOf(target),
      .Definition = sym->ScopeDefinedIn != nullptr ? SpanOf(FromPtr(sym->Name.get()), *sym->ScopeDefinedIn) : SourceSpan(),
      .Signatures = SignaturesOf(target, ns_scope),
      .Visibility = Str(analyse::utils::visibility_utils::VisibilityName(sym->GetVisibility()))
    });
  }

  // Iterate through all the type symbols on the namespace,
  // which are reachable like "namespace::Type".
  for (auto const *sym : ns_scope.GetAllTypeSymbols(true, false)) {
    if (sym == nullptr or not IsWritableTypeName(*sym, false)) { continue; }
    const auto definition_scope = sym->ScopeDefinedIn != nullptr ? sym->ScopeDefinedIn : &ns_scope;
    if (not analyse::utils::visibility_utils::IsModuleTypeVisible(*sym, *definition_scope, sm, meta)) { continue; }

    auto name = sym->Name->ToString();
    auto key = KeyOf("type", name);
    if (not seen.insert(std::move(key)).second) { continue; }

    members.emplace_back(Member{
      .Name = std::move(name),
      .Kind = "type",
      .Type = Str(),
      .Definition = DefinitionOfType(*sym),
      .Visibility = Str(analyse::utils::visibility_utils::VisibilityName(sym->GetVisibility()))
    });
  }

  // Iterate through all the namespace symbols on the namespace,
  // which are reachable like "namespace::inner_ns".
  for (const auto sym : ns_scope.GetAllNsSymbols(true)) {
    if (sym == nullptr or sym->Name == nullptr) { continue; }
    members.emplace_back(Member{
      .Name = sym->Name->ToString(),
      .Kind = "namespace",
      .Type = Str(),
      .Definition = SourceSpan()
    });
  }
  return members;
}

auto spp::lsp::resolution_index::Record(ResolvedName &&entry) -> void {
  // A name with no place in the source is one the compiler
  // made up (internally generated), and a name written in
  // another file is not what was asked for; neither kept.
  if (entry.Use.Generated or not Wants(entry.Use.File)) { return; }
  auto key = KeyOfSpan("use", entry.Use) + KeyOf(entry.Kind, entry.Name);
  if (not Current().Seen.insert(std::move(key)).second) { return; }
  Current().Entries.emplace_back(std::move(entry));
}

auto spp::lsp::resolution_index::RecordSignature(
  Ast const &arguments, ScopeManager const &sm, CompilerMetaData const &,
  Str name, Vec<Member> params) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &use_scope = *sm.CurrentScope;
  if (not WantsScope(use_scope)) { return; }
  auto span = RegionOf(arguments, use_scope);
  if (span.Generated) { return; }

  // One record per call, however many times the node is analysed.
  auto key = KeyOfSpan("call", span);
  if (not Current().SeenCalls.insert(std::move(key)).second) { return; }
  auto signature = Signature{
    .Arguments = std::move(span), .Name = std::move(name), .Params = std::move(params)
  };
  Current().Signatures.emplace_back(std::move(signature));
}

auto spp::lsp::resolution_index::RecordTypeMembers(
  Str owner, Scope const &type_scope, ScopeManager const &sm,
  CompilerMetaData const &meta) -> void {
  // Get the members of a type and create a member list containing
  // them, assigned against the owner type (pre-serialized).
  const auto readable = type_scope.Sups != Scope::SupsState::kPending or analyse::utils::on_demand::CanReadSups();
  if (owner.empty() or not WantsMembersYet(meta) or not readable) { return; }
  if (not Current().SeenOwners.insert(KeyOf("type", owner)).second) { return; }
  auto members = MembersOfTypeScope(type_scope, sm, meta);
  Current().Members.emplace_back(MemberList{
    .Owner = std::move(owner), .Of = "type", .Members = std::move(members)
  });
}

auto spp::lsp::resolution_index::RecordNamespaceMembers(
  Str owner, Scope const &ns_scope, ScopeManager const &sm,
  CompilerMetaData const &meta) -> void {
  // Get the members of a namespace and create a member list
  // containing them, assigned against the owner namespace
  // (pre-serialized).
  if (owner.empty() or not WantsMembersYet(meta)) { return; }
  if (not Current().SeenOwners.insert(KeyOf("ns", owner)).second) { return; }
  auto members = MembersOfNamespaceScope(ns_scope, sm, meta);
  Current().Members.emplace_back(MemberList{
    .Owner = std::move(owner), .Of = "namespace", .Members = std::move(members)
  });
}

auto spp::lsp::resolution_index::RecordNamespace(
  Ast const &use, ScopeManager const &sm, CompilerMetaData const &meta,
  Opt<NamespaceSymbol const&> sym_ptr) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &use_scope = *sm.CurrentScope;
  if (not sym_ptr.has_value() or not WantsScope(use_scope)) { return; }
  auto const &sym = *sym_ptr;

  // The definition is the span of the name within the scope
  // that the symbol was defined in.
  auto definition = SourceSpan();
  if (sym.LinkedScope != nullptr) {
    if (const auto mod_proto = AstAs<ModulePrototypeAst>(sym.LinkedScope->AstNode); mod_proto != nullptr) {
      definition = SourceSpan{
        .File = spp::utils::files::DisplayString(mod_proto->FilePath), .Generated = false
      };
    }
  }

  // And what the namespace holds is what is offered after a
  // "::" on it.
  if (sym.LinkedScope != nullptr) {
    RecordNamespaceMembers(NamespacePathOf(sym), *sym.LinkedScope, sm, meta);
  }

  // Call the master recorder function with the information
  // about this variable symbol.
  Record({
    .Use = SpanOf(use, use_scope),
    .Kind = "namespace",
    .Name = sym.Name != nullptr ? sym.Name->ToString() : Str(),
    .Type = NamespacePathOf(sym),
    .Definition = std::move(definition)
  });
}

auto spp::lsp::resolution_index::EnableFiles(
  Vec<Str> files)
  -> void {
  // Tell the state to keep the files if there are any,
  // otherwise nothing is being kept. Store the file list.
  Current().Where = files.empty() ? Kept::None : Kept::Files;
  Current().Files = std::move(files);
}

auto spp::lsp::resolution_index::EnableProject()
  -> void {
  // Tell the state to maintain indexes for the current
  // project (no vcs dependencies).
  Current().Where = Kept::Project;
  Current().VcsPrefix.clear();
}

auto spp::lsp::resolution_index::Disable()
  -> void {
  // Tell the state to not maintain indexes, and clear
  // the file list.
  Current().Where = Kept::None;
  Current().Files.clear();
}

auto spp::lsp::resolution_index::IsEnabled()
  -> bool {
  // The indexing is only enabled if the state is not
  // storing nothing.
  return Current().Where != Kept::None;
}

auto spp::lsp::resolution_index::Wants(
  Str const &file)
  -> bool {
  // A file is only wanted if the state is indexing the current
  // project and this is a non-vcs file, or a restricted file list
  // that contains this file. Otherwise, it is not wanted.
  switch (Current().Where) {
    case Kept::Files: return genex::contains(Current().Files, file);
    case Kept::Project: {
      auto &prefix = Current().VcsPrefix;
      if (prefix.empty()) {
        prefix = utils::files::DisplayString(std::filesystem::current_path() / "vcs" / "");
      }
      return not file.starts_with(prefix);
    }
    case Kept::None:
    default: return false;
  }
}

auto spp::lsp::resolution_index::WantsScope(
  Scope const &scope)
  -> bool {
  // Asked at every name a compile resolves, and almost always
  // answered "no": that answer is given before the scope's
  // module is even looked for.
  if (not IsEnabled()) { return false; }
  const auto formatter = scope.GetErrorFormatter();
  return formatter != nullptr and Wants(formatter->FilePath());
}

auto spp::lsp::resolution_index::RecordVariable(
  Ast const &use, ScopeManager const &sm, CompilerMetaData const &meta,
  Opt<VariableSymbol const&> sym_ptr) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &use_scope = *sm.CurrentScope;
  if (not sym_ptr.has_value() or not WantsScope(use_scope)) { return; }
  auto const &sym = *sym_ptr;

  // For symbols introduced via a "use" statement, we want to
  // get back to the actual cmp/fun definition in a different
  // module, through each "use" in turn.
  auto const *const target = sym.UseTarget();

  // The definition is the span of the name within the scope
  // that the symbol was defined in.
  auto definition = SourceSpan();
  if (target->ScopeDefinedIn != nullptr) {
    definition = SpanOf(FromPtr(target->Name.get()), *target->ScopeDefinedIn);
  }

  // What a value of this type holds is what an editor offers
  // after a "." on it. Track members of this variable's type
  // to load the completion menu.
  const auto type_name = TypeNameOf(*target);
  if (target->Type != nullptr) {
    if (const auto type_sym = use_scope.FindTypeSymbol(FromPtr(target->Type.get()));
      type_sym != nullptr and type_sym->LinkedScope != nullptr) {
      RecordTypeMembers(type_name, *type_sym->LinkedScope, sm, meta);
    }
  }

  // Call the master recorder function with the information
  // about this variable symbol.
  Record({
    .Use = SpanOf(use, use_scope),
    .Kind = KindOf(*target),
    .Name = sym.Name != nullptr ? sym.Name->ToString() : Str(),
    .Type = type_name,
    .Definition = std::move(definition),

    // Only cmp constants have their value recorded; a function
    // providing the $Func() value doesn't make any sense to
    // expose.
    .Value = target->Kind == VariableKind::Constant and target->CompTimeValue != nullptr
    ? target->CompTimeValue->ToString()
    : Str()
  });
}

auto spp::lsp::resolution_index::RecordType(
  Ast const &use, ScopeManager const &sm, CompilerMetaData const &meta,
  Opt<TypeSymbol const&> sym_ptr) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &use_scope = *sm.CurrentScope;
  if (not sym_ptr.has_value() or not WantsScope(use_scope)) { return; }
  auto const &sym = *sym_ptr;

  // And what the type itself holds is what is offered after a
  // "::" on its name.
  if (sym.LinkedScope != nullptr and sym.FqName() != nullptr) {
    RecordTypeMembers(sym.FqName()->ToString(), *sym.LinkedScope, sm, meta);
  }

  // Call the master recorder function with the information
  // about this variable symbol.
  Record({
    .Use = SpanOf(use, use_scope),
    .Kind = "type",
    .Name = sym.Name != nullptr ? sym.Name->ToString() : Str(),
    .Type = sym.FqName() != nullptr ? sym.FqName()->ToString() : Str(),
    .Definition = DefinitionOfType(sym)
  });
}

auto spp::lsp::resolution_index::RecordIdentifier(
  Ast const &use, ScopeManager const &sm, CompilerMetaData const &meta,
  Opt<VariableSymbol const&> sym) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  if (not WantsScope(*sm.CurrentScope)) { return; }

  // A name with no variable behind it can still be the root
  // of a path - the "std" of "std::mem::ops::mem_cmp".
  if (sym.has_value()) { return RecordVariable(use, sm, meta, sym); }
  RecordNamespace(
    use, sm, meta, FromPtr(sm.CurrentScope->FindNsSymbol(FromPtr(use.As<IdentifierAst>()))));
}

auto spp::lsp::resolution_index::RecordExpression(
  Ast const &use, ScopeManager const &sm, CompilerMetaData const &meta,
  FuncRef<Shared<TypeAst>()> infer) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &use_scope = *sm.CurrentScope;
  if (not WantsScope(use_scope)) { return; }

  // Get the type of the expression via the inference. The type
  // isn't passed in because we might not need it, which is why
  // the inference gets deferred.
  auto type = Shared<TypeAst>(nullptr);
  try { type = infer(); }
  catch (analyse::errors::SemanticError const &) { return; }
  if (type == nullptr) { return; }

  // What the expression produced is what a "." on it reaches
  // into, and a call or a chain of accesses is not a name that
  // anything else records.
  const auto written = type->ToString();
  if (const auto type_sym = use_scope.FindTypeSymbol(FromPtr(type.get()));
    type_sym != nullptr and type_sym->LinkedScope != nullptr) {
    RecordTypeMembers(written, *type_sym->LinkedScope, sm, meta);
  }

  // Call the master recorder function with the information
  // about this variable symbol.
  Record({
    .Use = SpanOf(use, use_scope),
    .Kind = "expression",
    .Name = Str(),
    .Type = written,
    .Definition = SourceSpan() // No written symbolic definition.
  });
}

auto spp::lsp::resolution_index::RecordNamespaceMember(
  IdentifierAst const &use, ScopeManager const &sm, CompilerMetaData const &meta,
  Scope const &ns_scope) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  if (not WantsScope(*sm.CurrentScope)) { return; }

  // When we have found a namespace member that it itself a
  // namespace, record it as so (pre-detected from postfix
  // static member access.
  RecordNamespace(use, sm, meta, FromPtr(ns_scope.FindNsSymbol(use, true)));
}

auto spp::lsp::resolution_index::RecordObjectInitializerArguments(
  Vec<ObjectInitializerArgumentKeywordAst*> const &args,
  Vec<Tup<Shared<IdentifierAst>, TypeRef, Scope*>> const &attrs,
  ScopeManager const &sm, CompilerMetaData const &) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &use_scope = *sm.CurrentScope;
  if (not WantsScope(use_scope)) { return; }

  const auto attr_name_of = [](auto const &attr) -> decltype(auto) {
    return genex::meta::deref(spp::get<0>(attr));
  };

  for (const auto arg : args) {
    // Find the corresponding attribute for the argument, skip
    // any non-matches.
    if (arg == nullptr or arg->Name == nullptr) { continue; }
    const auto match = genex::find(attrs, *arg->Name, attr_name_of);
    if (match == attrs.end()) { continue; }

    auto const &[attr_name, attr_type, attr_scope] = *match;
    if (attr_scope == nullptr) { continue; }

    // Call the master recorder function with the information
    // about this object initializer argument.
    Record({
      .Use = SpanOf(FromPtr(arg->Name.get()), use_scope),
      .Kind = "attribute",
      .Name = arg->Name->ToString(),
      .Type = attr_type.Id != nullptr ? attr_type.AstIn(*attr_scope)->ToString() : Str(),
      .Definition = SpanOf(FromPtr(attr_name.get()), *attr_scope)
    });
  }
}

auto spp::lsp::resolution_index::RecordFnCallArguments(
  FunctionCallArgumentGroupAst const &arg_group, ScopeManager const &sm, CompilerMetaData const &meta,
  FunctionPrototypeAst const &proto, Scope const &overload_scope) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &use_scope = *sm.CurrentScope;
  if (not WantsScope(use_scope) or proto.FnParamGroup == nullptr) { return; }
  auto const &params = proto.FnParamGroup->Params;

  // What the call takes, for the names offered between its
  // brackets.
  auto taken = Vec<Member>();
  for (auto const &param : params) {
    const auto param_name = param->ExtractName();
    if (param_name == nullptr) { continue; }
    taken.emplace_back(Member{
      .Name = param_name->ToString(),
      .Kind = "parameter",
      .Type = param->Type.Written != nullptr ? param->Type.Get()->ToString() : Str(),
      .Definition = {}
    });
  }

  // Record the signature.
  RecordSignature(
    arg_group, sm, meta, proto.Name != nullptr ? proto.Name->ToString() : Str(), std::move(taken));

  for (const auto kw_arg : arg_group.GetKeywordArgs()) {
    // Find the parameter the written name refers to, skipping
    // any non-matches.
    auto const &written = kw_arg->Name;
    const auto match = genex::find_if(params, [&](auto const &param) {
      const auto param_name = param->ExtractName();
      return param_name != nullptr and *param_name == *written;
    });
    if (match == params.end()) { continue; }

    auto const &param = *match;
    const auto param_name = param->ExtractName();

    // Call the master recorder function with the information
    // about this object initializer argument.
    Record({
      .Use = SpanOf(FromPtr(written.get()), use_scope),
      .Kind = "parameter",
      .Name = written->ToString(),
      .Type = param->Type.Written != nullptr ? param->Type.Get()->ToString() : Str(),
      .Definition = SpanOf(FromPtr(param_name.get()), overload_scope)
    });
  }
}

auto spp::lsp::resolution_index::RecordCompTimeValue(
  Ast const &name, ScopeManager const &sm, CompilerMetaData const &,
  Str value) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &use_scope = *sm.CurrentScope;
  if (value.empty() or not WantsScope(use_scope)) { return; }

  // Check that the constant is not a compiler-generated $Func
  // mock type.
  auto where = SpanOf(name, use_scope);
  if (where.Generated) { return; }
  auto key = KeyOfSpan("value", where);
  if (not Current().SeenValues.insert(std::move(key)).second) { return; }

  // Give the compiler generated value to the entry that holds
  // its definition (resolve reserved slot).
  for (auto &entry : Current().Entries) {
    if (entry.Definition.Generated or entry.Definition.File != where.File) { continue; }
    if (entry.Definition.StartLine != where.StartLine or entry.Definition.StartCol != where.StartCol) { continue; }
    entry.Value = value;
  }

  // Store the value into the state too.
  Current().Values.emplace_back(CompTimeValue{
    .Where = std::move(where), .Name = name.ToString(), .Value = std::move(value)
  });
}

auto spp::lsp::resolution_index::RecordInactive(
  ErrorFormatter const &formatter, const std::size_t start, const std::size_t end) -> void {
  // Only for a file being indexed, and only for source that was
  // written: a generated member has no position to grey out.
  if (not IsEnabled() or not Wants(formatter.FilePath()) or start == 0) { return; }
  Current().Inactive.emplace_back(InactiveRegion{.Where = formatter.SpanAcross(start, end)});
}

auto spp::lsp::resolution_index::RecordOverridables(
  SupPrototypeExtensionAst const &ext, Scope const &super_scope,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Only a block written in an indexed file, once per block however many times
  // it is analysed.
  auto const &ext_scope = *sm.CurrentScope;
  if (not WantsScope(ext_scope)) { return; }
  auto where = RegionOf(ext, ext_scope);
  if (where.Generated) { return; }
  if (not Current().SeenExtensions.insert(KeyOfSpan("ext", where)).second) { return; }

  // The superclass methods this block already overrides, found the way the
  // override check finds them.
  auto written = Set<FunctionPrototypeAst const*>();
  for (auto const &member : ext.Impl->Members) {
    const auto fn = SupMemberAsMethod(*member);
    if (fn == nullptr or member->GetAstScope() == nullptr) { continue; }
    if (const auto base = analyse::utils::fn_signatures::CheckForConflictingOverride(
      *member->GetAstScope(), super_scope, *fn, sm, meta)) {
      written.insert(base);
    }
  }

  // Every name the superclass has an abstract or virtual method under, from the
  // blocks superimposed over it.
  auto names = Vec<IdentifierAst const*>();
  for (auto const *scope : super_scope.GetSupScopes()) {
    if (scope->AstNode == nullptr) { continue; }
    for (const auto member : AstBody(FromPtr(scope->AstNode))) {
      const auto fn = SupMemberAsMethod(*member);
      if (fn == nullptr or not(fn->AbstractAnnotation or fn->VirtualAnnotation)) { continue; }
      if (genex::none_of(names, [&](auto const *n) { return n->NameId() == fn->Name->NameId(); })) {
        names.emplace_back(fn->Name.get());
      }
    }
  }

  // What a call on the superclass reaches under each name, with overrides
  // applied: an abstract or virtual one left there is one this block can
  // override, unless it already does.
  auto methods = Vec<Overridable>();
  auto seen = Set<Str>();
  for (auto const *name : names) {

    // For every available super class name, get the methods off of it. Then,
    // filter out if they've been overridden ("written") or they're not abstract
    // or virtual.
    for (auto const &entry : analyse::utils::overload_resolution::MethodsOf(super_scope, *name)) {
      auto const *proto = entry.Proto;
      if (proto == nullptr or written.contains(proto)) { continue; }
      if (not(proto->AbstractAnnotation or proto->VirtualAnnotation)) { continue; }
      auto prototype = PrototypeOf(*proto);
      if (not seen.insert(prototype).second) { continue; }
      methods.emplace_back(Overridable{
        .Name = proto->Name->ToString(),
        .Prototype = std::move(prototype),
        .Modifier = proto->AbstractAnnotation ? "abstract" : "virtual",
        .Definition = entry.FnScope != nullptr ? SpanOf(FromPtr(proto->Name.get()), *entry.FnScope) : SourceSpan()
      });
    }
  }

  // The names as written, which is what an editor matches the
  // block by: by now "LoadTarget" has qualified "ext.Name".
  const auto as_written = [](TypeAst const &type) -> Str {
    return type.WrittenText().empty() ? type.ToString() : type.WrittenText();
  };

  // An empty list is kept too: it says the block has nothing
  // left to override, rather than that it was never looked at.
  Current().Overridables.emplace_back(OverridableList{
    .Where = std::move(where), .Name = as_written(*ext.Name), .SuperCls = as_written(*ext.SuperCls),
    .Methods = std::move(methods)
  });
}

auto spp::lsp::resolution_index::RecordScopeOf(
  Ast const &node, ScopeManager const &sm, const bool whole_file) -> void {
  // If we are not bothered about this scope, then return early;
  // no work needs to be done here.
  auto const &scope = *sm.CurrentScope;
  if (not WantsScope(scope)) { return; }

  // A module's own scope covers its file; anything else covers
  // what the node that made it does [function/class]-enclosing.
  auto where = whole_file ? scope.GetErrorFormatter()->SpanOfWholeFile() : RegionOf(node, scope);
  if (where.Generated) { return; }
  auto key = KeyOfSpan("scope", where);
  if (not Current().SeenScopes.insert(std::move(key)).second) { return; }

  // The variable symbols within the scope.
  auto names = Vec<Member>();
  auto seen = Set<Str>();
  for (const auto sym : scope.GetAllVarSymbols(true, false)) {
    if (sym == nullptr or not IsWritableVarName(*sym)) { continue; }
    auto name = sym->Name->ToString();
    if (not seen.insert(KeyOf("var", name)).second) { continue; }
    auto const &target = *sym->UseTarget();
    names.emplace_back(Member{
      .Name = std::move(name),
      .Kind = KindOf(target),
      .Type = TypeNameOf(target),
      .Definition = sym->ScopeDefinedIn != nullptr ? SpanOf(FromPtr(sym->Name.get()), *sym->ScopeDefinedIn) : SourceSpan()
    });
  }

  // The type symbols within the scope.
  for (const auto sym : scope.GetAllTypeSymbols(true, false)) {
    if (sym == nullptr or not IsWritableTypeName(*sym, true)) { continue; }
    auto name = sym->Name->ToString();
    if (not seen.insert(KeyOf("type", name)).second) { continue; }
    names.emplace_back(Member{.Name = std::move(name), .Kind = "type", .Type = Str(), .Definition = {}});
  }

  // Store all the members against the span being tracked.
  if (names.empty()) { return; }
  Current().Scopes.emplace_back(
    NamesInScope{.Where = std::move(where), .Names = std::move(names)});
}

auto spp::lsp::resolution_index::GetAllOverridables()
  -> Vec<OverridableList> const& {
  // Getter for the overridables, for json for the IDEA plugin.
  return Current().Overridables;
}

auto spp::lsp::resolution_index::GetAllEntries()
  -> Vec<ResolvedName> const& {
  // Getter for the entries, for json for the IDEA plugin.
  return Current().Entries;
}

auto spp::lsp::resolution_index::GetAllMembers()
  -> Vec<MemberList> const& {
  // Getter for the members, for json for the IDEA plugin.
  return Current().Members;
}

auto spp::lsp::resolution_index::GetAllComptimeValues()
  -> Vec<CompTimeValue> const& {
  // Getter for the comptime values, for json for the IDEA plugin.
  return Current().Values;
}

auto spp::lsp::resolution_index::GetAllSignatures()
  -> Vec<Signature> const& {
  // Getter for the signatures, for json for the IDEA plugin.
  return Current().Signatures;
}

auto spp::lsp::resolution_index::GetAllScopes()
  -> Vec<NamesInScope> const& {
  // Getter for the scopes, for json for the IDEA plugin.
  return Current().Scopes;
}

auto spp::lsp::resolution_index::GetAllInactive()
  -> Vec<InactiveRegion> const& {
  // Getter for the inactive regions, for json for the IDEA plugin.
  return Current().Inactive;
}

auto spp::lsp::resolution_index::Clear()
  -> void {
  Current().Entries.clear();
  Current().Seen.clear();
  Current().Members.clear();
  Current().SeenOwners.clear();
  Current().Signatures.clear();
  Current().SeenCalls.clear();
  Current().Scopes.clear();
  Current().SeenScopes.clear();
  Current().Values.clear();
  Current().SeenValues.clear();
  Current().Inactive.clear();
  Current().Overridables.clear();
  Current().SeenExtensions.clear();
}
