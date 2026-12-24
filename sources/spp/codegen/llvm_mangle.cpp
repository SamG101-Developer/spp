module spp.codegen.llvm_mangle;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.asts.cmp_statement_ast;
import spp.asts.convention_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.numbers;
import spp.utils.strings;
import genex;

namespace spp::codegen::mangle {
  /// The generics bound around "scope", outermost first: by identity, then as
  /// a backtrace shows them ("[T=S32, n=3_uz]"); both empty with none.
  static auto MangleBoundGns(
    analyse::scopes::Scope const &scope)
    -> Pair<Str, Str>;

  /// "parts" between "[" and "]", comma separated.
  static auto JoinArgs(
    Span<Str const> parts)
    -> Str;

  /// The nearest "sup" block around "scope" that is not a function's "$"
  /// mock ("sup $f ext FunRef[...]"), which every function is written in: the
  /// type it is written over, the type it extends (if it does), and its
  /// generic parameters (if it has any). All null for a free function or a
  /// module's constant. A tuple, not a struct of its own: GCC 17 stops on this
  /// file with one ("gcc-verify-unstripped-args-ice").
  static auto EnclosingSup(
    analyse::scopes::Scope const &scope)
    -> Tup<asts::TypeAst const*, asts::TypeAst const*, asts::GenericParameterGroupAst const*>;

  /// "Self" as the type it stands for: the class its linked scope belongs to,
  /// unless that is itself.
  static auto ResolveSelf(
    analyse::scopes::TypeSymbol const &type_sym)
    -> analyse::scopes::TypeSymbol const&;

  /// A type's last name, as a symbol's readable part shows its owner: "W" for
  /// "std::w::W[S32]", and "{closure}" for a closure's type.
  static auto ReadableHead(
    asts::TypeAst const &type)
    -> Str;

  /// A type argument by its identity: its convention, then the symbol filed
  /// under it unless that is the type being named ("naming"), else the type
  /// the identity builds as spelled. One spelling names different types from
  /// different modules, and different spellings (an alias, its target) name
  /// one type.
  static auto MangleTypeId(
    analyse::scopes::Scope const &scope, const analyse::scopes::TypeId id,
    Opt<analyse::scopes::TypeSymbol const&> naming) -> Str;

  /// "MangleTypeId" for a written type argument, read in "scope"; as spelled
  /// where there is no scope to read it in, or it has no identity there.
  static auto MangleTypeArg(
    asts::TypeAst const &type,
    Opt<analyse::scopes::Scope const&> scope,
    Opt<analyse::scopes::TypeSymbol const&> naming)
    -> Str;

  /// A comp identity ("CompKey") written out, for a value that builds no ast
  /// to print (an opaque one): a value as its literal ("V2_uz"), a comp
  /// parameter by its module and name ("Cmain.n"), a pack
  /// ("P(V1_uz, Cmain.n)"), an operation over two of them
  /// ("(Cmain.n + V1_uz)"), a constant named through a type
  /// ("M<type>.name", the type as "MangleTypeId" writes it), or anything else
  /// as its spelling, length-prefixed ("O5:x.y()"). None is a counter or an
  /// address, so a symbol reads the same however much was compiled before it.
  /// The prefixes keep a value and a parameter apart, and the brackets keep
  /// "(a + b) * c" and "a + (b * c)" apart.
  static auto MangleCompKey(
    analyse::scopes::Scope const &scope,
    analyse::scopes::CompKey const &node)
    -> Str;

  /// A comp argument by its identity ("Scope::CompAstOf"): "1_uz + 1_uz" and
  /// "2_uz" are one value, and print alike. The identity written out where it
  /// builds no value (an opaque one).
  static auto MangleCompId(
    analyse::scopes::Scope const &scope,
    const analyse::scopes::CompId id)
    -> Str;

  /// A type pack's list ("IsPackTypeId") as its elements, positionally, as it
  /// is written.
  static auto ManglePackTypeId(
    analyse::scopes::Scope const &scope,
    const analyse::scopes::TypeId id,
    Opt<analyse::scopes::TypeSymbol const&> naming)
    -> Vec<Str>;

  /// "ManglePackTypeId" for a comp pack's list ("IsPackCompId").
  static auto ManglePackCompId(
    analyse::scopes::Scope const &scope,
    const analyse::scopes::CompId id)
    -> Vec<Str>;

  /// "MangleTypeArg" for a written comp argument; as spelled where there is
  /// no scope to read it in, or it has no identity there.
  static auto MangleCompArg(
    asts::ExpressionAst const &value,
    Opt<analyse::scopes::Scope const&> scope)
    -> Str;

  /// A generic argument list, each argument printed by its
  /// identity ("MangleTypeArg", "MangleCompArg").
  static auto MangleGnArgs(
    Span<Unique<asts::GenericArgumentAst> const> args,
    Opt<analyse::scopes::Scope const&> scope,
    Opt<analyse::scopes::TypeSymbol const&> naming)
    -> Str;

  /// A type as a backtrace shows it: each name without its namespace, a tuple
  /// as "(A, B)", and a variant as "A or B". Only for reading: uniqueness
  /// comes from the hash on the symbol, not from this.
  static auto ShortTypeName(
    asts::TypeAst const &type)
    -> Str;



  /// "MangleTypeName" without its cache.
  static auto MangleTypeNameUncached(
    analyse::scopes::TypeSymbol const &type_sym)
    -> Str;
}

auto spp::codegen::mangle::MangleTypeId(
  analyse::scopes::Scope const &scope, const analyse::scopes::TypeId id,
  Opt<analyse::scopes::TypeSymbol const&> naming) -> Str {
  // The convention from the key ("&", "&mut "), then the type by its symbol;
  // spelled from a type built off the key only when there is none to name it.
  const auto conv = analyse::scopes::HeaderOf(id).Conv;
  const auto out = conv != 0
    ? analyse::scopes::ConventionAstOf(static_cast<asts::ConventionTag>(conv))->ToString()
    : Str();
  const auto bare = analyse::scopes::BareOf(id);
  if (auto const *const sym = scope.FindTypeSymbolById(bare); sym != nullptr and sym != ToPtr(naming)) {
    return out + MangleTypeName(*sym);
  }
  const auto named = scope.TypeAstOf(bare);
  if (named == nullptr) { Ice("a type argument with no symbol and no type to name it was mangled"); }
  return out + named->ToString();
}

auto spp::codegen::mangle::MangleTypeArg(
  asts::TypeAst const &type,
  Opt<analyse::scopes::Scope const&> scope,
  Opt<analyse::scopes::TypeSymbol const&> naming)
  -> Str {
  const auto id = scope.has_value() ? scope->TypeIdOf(type) : nullptr;
  return id != nullptr ? MangleTypeId(*scope, id, naming) : type.ToString();
}

auto spp::codegen::mangle::MangleCompKey(
  analyse::scopes::Scope const &scope,
  analyse::scopes::CompKey const &node)
  -> Str {
  using Kind = analyse::scopes::CompKey::Part;
  switch (node.Kind) {
    case Kind::Value:
      if (auto const *const value = node.AsBool(); value != nullptr) { return *value ? "Vtrue" : "Vfalse"; }
      if (auto const *const value = node.AsFloat(); value != nullptr) {
        return "V" + *spp::utils::numbers::ApFloatToStr(*value) + "_" + node.Text;
      }
      return "V" + spp::utils::numbers::ApIntToStr(*node.AsInt(), node.Text) + "_" + node.Text;
    case Kind::Param: {
      auto const *const param = analyse::scopes::FindGnCompParamById(node.ParamId);
      if (param == nullptr or param->ScopeDefinedIn == nullptr) {
        Ice("a comp parameter that is declared nowhere was mangled");
      }
      return "C" + MangleModName(*param->ScopeDefinedIn) + "." + param->Name->ToString();
    }
    case Kind::Opaque:
      return "O" + std::to_string(node.Text.size()) + ":" + node.Text;
    case Kind::Member:
      return "M" + MangleTypeId(scope, analyse::scopes::TypeIdOfWord(node.Type), Nullopt)
        + "." + Str(spp::utils::InternedText(node.Name));
    case Kind::Pack: {
      auto out = Str("P(");
      for (auto i = 0uz; i < node.Kids.size(); ++i) {
        if (i != 0) { out += ", "; }
        out += MangleCompKey(scope, *node.Kids[i]);
      }
      return out + ")";
    }
    case Kind::Op:
      return "(" + MangleCompKey(scope, *node.Kids[0]) + " " + node.Text + " "
        + MangleCompKey(scope, *node.Kids[1]) + ")";
    default:
      Ice("a comp value of a kind the mangler does not write was mangled");
  }
}

auto spp::codegen::mangle::MangleCompId(
  analyse::scopes::Scope const &scope,
  const analyse::scopes::CompId id)
  -> Str {
  if (id == nullptr) { Ice("a comp argument with no identity was mangled"); }
  const auto value = scope.CompAstOf(id);
  return value != nullptr ? value->ToString() : MangleCompKey(scope, *id);
}

auto spp::codegen::mangle::ManglePackTypeId(
  analyse::scopes::Scope const &scope,
  const analyse::scopes::TypeId id,
  Opt<analyse::scopes::TypeSymbol const&> naming)
  -> Vec<Str> {
  return analyse::scopes::HeaderOf(id).PackElements
    | genex::views::transform([&](const analyse::scopes::TypeId elem) { return MangleTypeId(scope, elem, naming); })
    | genex::to<Vec>();
}

auto spp::codegen::mangle::ManglePackCompId(
  analyse::scopes::Scope const &scope,
  const analyse::scopes::CompId id)
  -> Vec<Str> {
  return id->Kids
    | genex::views::transform([&](const analyse::scopes::CompId elem) { return MangleCompId(scope, elem); })
    | genex::to<Vec>();
}

auto spp::codegen::mangle::MangleCompArg(
  asts::ExpressionAst const &value,
  Opt<analyse::scopes::Scope const&> scope)
  -> Str {
  const auto id = scope.has_value() ? scope->CompIdOf(value) : nullptr;
  return id != nullptr ? MangleCompId(*scope, id) : value.ToString();
}

auto spp::codegen::mangle::MangleGnArgs(
  const Span<Unique<asts::GenericArgumentAst> const> args,
  Opt<analyse::scopes::Scope const&> scope,
  Opt<analyse::scopes::TypeSymbol const&> naming)
  -> Str {
  auto parts = Vec<Str>();
  for (auto const &arg : args) {
    const auto key = arg->KeywordName() != nullptr ? arg->KeywordName()->ToString() + "=" : Str();
    parts.push_back(key + (arg->IsTypeArg()
      ? MangleTypeArg(*arg->TypeVal, scope, naming)
      : MangleCompArg(*arg->CompVal.Get(), scope)));
  }
  return JoinArgs(parts);
}

auto spp::codegen::mangle::ShortTypeName(
  asts::TypeAst const &type)
  -> Str {
  auto out = Str();
  if (auto const *conv = type.GetConvention(); conv != nullptr) { out += conv->ToString(); }
  const auto bare = type.WithoutConvention();
  auto const *last = bare->LastTypePart();
  if (last == nullptr) { return out + bare->ToString(); }

  const auto args = last->GnArgGroup != nullptr
    ? Span<Unique<asts::GenericArgumentAst> const>(last->GnArgGroup->Args)
    : Span<Unique<asts::GenericArgumentAst> const>();
  const auto short_arg = [](asts::GenericArgumentAst const &arg) -> Str {
    return arg.IsTypeArg() ? ShortTypeName(*arg.TypeVal) : arg.CompVal.Get()->ToString();
  };
  const auto join = [&](auto const &list, Str const &sep) {
    auto joined = Str();
    for (auto i = 0uz; i < list.size(); ++i) { joined += (i != 0 ? sep : Str()) + short_arg(*list[i]); }
    return joined;
  };

  const auto head = bare->WithoutGns()->ToString();
  if (head == "std::tuple::Tup") { return out + "(" + join(args, ", ") + ")"; }
  if (head == "std::variant::Var") { return out + join(args, " or "); }

  // A closure's type is named after an address, which
  // reads as noise and changes every build.
  if (last->Name.starts_with("$closure$")) { return out + "{closure}"; }
  out += last->Name;
  return args.empty() ? out : out + "[" + join(args, ", ") + "]";
}

auto spp::codegen::mangle::EnclosingSup(
  analyse::scopes::Scope const &scope)
  -> Tup<asts::TypeAst const*, asts::TypeAst const*, asts::GenericParameterGroupAst const*> {
  using Owner = Tup<asts::TypeAst const*, asts::TypeAst const*, asts::GenericParameterGroupAst const*>;
  for (auto const *ancestor = &scope; ancestor != nullptr; ancestor = ancestor->Parent) {
    auto const *const node = ancestor->AstNode;
    if (node == nullptr) { continue; }
    auto owner = Owner(nullptr, nullptr, nullptr);
    if (auto const *const sup = node->To<asts::SupPrototypeFunctionsAst>(); sup != nullptr) {
      owner = {sup->Name.get(), nullptr, sup->GnParamGroup.get()};
    }
    else if (auto const *const ext = node->To<asts::SupPrototypeExtensionAst>(); ext != nullptr) {
      owner = {ext->Name.get(), ext->SuperCls.get(), ext->GnParamGroup.get()};
    }
    auto const *const name = spp::get<0>(owner);
    if (name != nullptr and not name->ToString().starts_with('$')) { return owner; }
  }
  return {nullptr, nullptr, nullptr};
}

auto spp::codegen::mangle::ResolveSelf(
  analyse::scopes::TypeSymbol const &type_sym)
  -> analyse::scopes::TypeSymbol const& {
  auto const *const linked = type_sym.LinkedSymbol();
  if (not type_sym.IsSelf() or linked == &type_sym or linked->IsSelf()) { return type_sym; }
  return *linked;
}

auto spp::codegen::mangle::ReadableHead(
  asts::TypeAst const &type)
  -> Str {
  auto const *const last = type.WithoutConvention()->LastTypePart();
  if (last == nullptr) { return type.ToString(); }
  return last->Name.starts_with("$closure$") ? Str("{closure}") : last->Name;
}

auto spp::codegen::mangle::JoinArgs(
  const Span<Str const> parts)
  -> Str {
  auto out = Str("[");
  for (auto i = 0uz; i < parts.size(); ++i) { out += (i != 0 ? ", " : "") + parts[i]; }
  return out + "]";
}

auto spp::codegen::mangle::MangleTypeName(
  analyse::scopes::TypeSymbol const &type_sym)
  -> Str {
  // Cached on the symbol until a type's structure (or the scope tree) changes
  // ("_CachedMangledName").
  const auto generation = analyse::scopes::TypeStructureGeneration();
  if (type_sym._CachedMangledNameGen == generation) { return type_sym._CachedMangledName; }
  type_sym._CachedMangledName = MangleTypeNameUncached(type_sym);
  type_sym._CachedMangledNameGen = generation;
  return type_sym._CachedMangledName;
}

auto spp::codegen::mangle::MangleTypeNameUncached(
  analyse::scopes::TypeSymbol const &type_sym)
  -> Str {
  // An instantiation is printed off its identity: its template's qualified
  // name, then each argument as the symbol filed under it (else its
  // identity's name). Its spelled arguments, read in its own scope, would be
  // read through its own bindings, which can name the parameters they bind
  // ("Args" bound to "Tup[FunMov[Args, Out], Args]") and grow.
  using analyse::scopes::TypeKey;
  if (type_sym.Id != nullptr and type_sym.LinkedScope != nullptr
    and analyse::scopes::HeaderOf(type_sym.Id).Kind == TypeKey::Tag::Inst) {
    auto const &scope = *type_sym.LinkedScope;
    auto const *const tmpl = analyse::scopes::HeaderOf(type_sym.Id).Symbol();
    auto parts = Vec<Str>();
    for (auto const &arg : analyse::scopes::ArgsOf(analyse::scopes::HeaderOf(type_sym.Id).Args)) {
      if (analyse::scopes::IsPackTypeId(arg.TypeVal)) {
        parts.append_range(ManglePackTypeId(scope, arg.TypeVal, type_sym));
      }
      else if (analyse::scopes::IsPackCompId(arg.CompVal)) {
        parts.append_range(ManglePackCompId(scope, arg.CompVal));
      }
      else {
        const auto name = arg.Named ? analyse::scopes::ParamNameOf(arg.Slot) + "=" : Str();
        parts.push_back(name + (arg.TypeVal != nullptr
          ? MangleTypeId(scope, arg.TypeVal, type_sym)
          : MangleCompId(scope, arg.CompVal)));
      }
    }
    return tmpl->FqName()->WithoutGns()->ToString() + JoinArgs(parts);
  }

  // The qualified head is built from the scope tree, so
  // it reads the same however the type was written; the
  // arguments are printed by what they resolve to
  // ("MangleGnArgs").
  const auto fq_name = type_sym.FqName();
  auto const *last = fq_name->LastTypePart();
  if (last == nullptr or last->GnArgGroup == nullptr or last->GnArgGroup->Args.empty()) {
    return fq_name->ToString();
  }
  return fq_name->WithoutGns()->ToString()
    + MangleGnArgs(last->GnArgGroup->Args, FromPtr(type_sym.LinkedScope), type_sym);
}

auto spp::codegen::mangle::MangleBoundGns(
  analyse::scopes::Scope const &scope)
  -> Pair<Str, Str> {
  auto gns_identity = Vec<Str>();
  auto gns_readable = Vec<Str>();
  for (auto const &gn : scope.BoundGns()) {
    const auto key = (gn.Type != nullptr ? gn.Type->Name->ToString() : gn.Comp->Name->ToString()) + "=";
    if (gn.Value.IsComp()) {
      const auto value = MangleCompId(scope, gn.Value.Comp);
      gns_identity.push_back(key + value);
      gns_readable.push_back(key + value);
      continue;
    }
    // A pack ("..Ts" bound to "Copy, Integral") as its elements, in brackets.
    const auto elems = analyse::scopes::IsPackTypeId(gn.Value.Type)
      ? analyse::scopes::HeaderOf(gn.Value.Type).PackElements
      : Vec<analyse::scopes::TypeId>{gn.Value.Type};
    auto elems_identity = Vec<Str>();
    auto elems_readable = Vec<Str>();
    for (const auto elem : elems) {
      auto const *const elem_sym = scope.FindTypeSymbolById(elem);
      elems_identity.push_back(MangleTypeId(scope, elem, Nullopt));
      elems_readable.push_back(elem_sym != nullptr ? ShortTypeName(*elem_sym->FqName()) : Str());
    }
    const auto is_pack = analyse::scopes::IsPackTypeId(gn.Value.Type);
    gns_identity.push_back(key + (is_pack ? JoinArgs(elems_identity) : elems_identity[0]));
    gns_readable.push_back(key + (is_pack ? JoinArgs(elems_readable) : elems_readable[0]));
  }
  if (gns_identity.empty()) { return {Str(), Str()}; }
  return {JoinArgs(gns_identity), JoinArgs(gns_readable)};
}

auto spp::codegen::mangle::MangleModName(
  analyse::scopes::Scope const &mod_scope)
  -> Str {
  // The named ancestors, outermost first, joined with "::"; a block's scope
  // ("<sup#...>", "<case#...>") names nothing a reader wrote.
  auto names = mod_scope.GetAncestors()
    | genex::views::reverse
    | genex::views::filter([](auto *scope) { return not scope->NameAsString().contains("<"); })
    | genex::views::transform([](auto *scope) { return scope->NameAsString(); })
    | genex::to<Vec>();
  auto out = Str();
  for (auto i = 0uz; i < names.size(); ++i) { out += (i != 0 ? "::" : "") + names[i]; }
  return out;
}

auto spp::codegen::mangle::MangleCmpName(
  analyse::scopes::Scope const &owner_scope,
  asts::CmpStatementAst const &cmp_stmt)
  -> Str {
  // The module, the header of its "sup" block as written, then the
  // constant's name. As written: one global for every instantiation of a
  // generic block ("monomorphization"), and one block per header, so two
  // blocks over one type ("Arr[T, n]", "Arr[U8, n]") stay apart. A constant
  // read in a scope with bindings (a comp generic parameter's, one per
  // instantiation) is told apart by them, as a function is, and by its type:
  // "f[cmp n: Bool or S32]" and "g[cmp n: Bool or U8]" both bind "n=true".
  const auto [owner, ext, gns] = EnclosingSup(owner_scope);
  auto head = Str();
  if (owner != nullptr) {
    head = "::<sup ";
    if (gns != nullptr and not gns->Params.empty()) { head += gns->ToString() + " "; }
    head += owner->ToString() + (ext != nullptr ? " ext " + ext->ToString() : Str()) + ">";
  }
  const auto [gns_identity, gns_readable] = MangleBoundGns(owner_scope);
  const auto name = MangleModName(owner_scope) + head + "::" + cmp_stmt.Name->Val;
  if (gns_identity.empty()) { return name; }
  auto const *const type_sym = owner_scope.FindTypeSymbol(FromPtr(cmp_stmt.Type.Get().get()));
  if (type_sym == nullptr) { Ice(cmp_stmt, "a constant's type has no symbol"); }
  const auto identity = name + gns_identity + "#" + MangleTypeName(ResolveSelf(*type_sym));
  return name + gns_readable + std::format("$h{:016x}", utils::strings::Fnv1a64(identity));
}

auto spp::codegen::mangle::MangleFnName(
  analyse::scopes::Scope const &owner_scope,
  asts::FunctionPrototypeAst const &fun_proto)
  -> Str {
  // The readable part: the module, the type a method is written over, the
  // name, then the bound generics as a backtrace shows them. The identity
  // hashed after it holds what keeps overloads apart: the owner's whole type
  // and the type its block extends, the generics by identity, and the
  // signature by S++ type ("f(x: S32)" and "f(x: U32)" both lower to "i32";
  // s++ overloads on the return type too).
  auto readable = MangleModName(owner_scope);
  auto identity = readable;
  if (const auto [owner, ext, gns] = EnclosingSup(owner_scope); owner != nullptr) {
    auto const *const self_sym = owner_scope.FindSelfSymbol();
    auto const *const ext_sym = ext != nullptr ? owner_scope.FindTypeSymbol(FromPtr(ext)) : nullptr;
    readable += "::" + ReadableHead(self_sym != nullptr ? *ResolveSelf(*self_sym).FqName() : *owner);
    identity += "#" + (self_sym != nullptr ? MangleTypeName(ResolveSelf(*self_sym)) : owner->ToString());
    if (ext != nullptr) {
      identity += "#ext " + (ext_sym != nullptr ? MangleTypeName(ResolveSelf(*ext_sym)) : ext->ToString());
    }
  }
  readable += "::" + fun_proto.Name->Val;
  identity += "#" + fun_proto.Name->Val;

  // The generics bound around the function: its own and its owner's.
  const auto [gns_identity, gns_readable] = MangleBoundGns(owner_scope);
  readable += gns_readable;
  identity += gns_identity;

  // The return type, then each parameter's, with its convention ("&A" and
  // "&mut A" are two overloads; a type's symbol holds none). An instantiation
  // of a variadic function has a parameter per element ("monomorphization::
  // ExpandClosedPack"), so two differing only in argument count differ here.
  const auto signature_part = [&](asts::TypeAst const *type) {
    auto const *const sym = owner_scope.FindTypeSymbol(FromPtr(type));
    if (sym == nullptr) { Ice(fun_proto, "a function's signature names a type with no symbol"); }
    auto const *const conv = type->GetConvention();
    return "#" + (conv != nullptr ? conv->ToString() : Str()) + MangleTypeName(ResolveSelf(*sym));
  };
  identity += signature_part(fun_proto.ReturnType.Get().get());
  for (auto const &param : fun_proto.FnParamGroup->Params) { identity += signature_part(param->Type.Get().get()); }
  return readable + std::format("$h{:016x}", utils::strings::Fnv1a64(identity));
}

auto spp::codegen::mangle::MangleClosureName(
  Str const &enclosing,
  const std::size_t index)
  -> Str {
  // Nested inside the enclosing function's readable name,
  // keeping its hash, so closures of different overloads
  // stay apart and a closure within a closure reads as a
  // path.
  const auto hash_at = enclosing.rfind("$h");
  const auto readable = hash_at == Str::npos ? enclosing : enclosing.substr(0, hash_at);
  const auto hash = hash_at == Str::npos ? Str() : enclosing.substr(hash_at);
  return readable + "::{closure#" + std::to_string(index) + "}" + hash;
}
