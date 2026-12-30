module;
#include <spp/macros.hpp>

export module spp.analyse.scopes.scope;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbol_table;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.memory_state;
import spp.utils.types;
import std;
import sys;

use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);
use(spp::asts, struct TypeIdentifierAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct ScopeTree);
use(spp::analyse::scopes, struct Symbol);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::scopes, struct NamespaceSymbol);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::compiler, struct Module);
use(spp::utils::errors, class ErrorFormatter);

namespace spp::analyse::scopes {
  SPP_EXP_CLS using ScopeName = Variant<
    ScopeIdentifierName,
    ScopeTypeIdentifierName,
    ScopeBlockName>;
}

namespace spp::analyse::scopes {
  /// A counter that increments whenever a scope's place in
  /// the scope tree changes. This is because we can't reuse
  /// the cached fully qualified type, as this is derived from
  /// the scope chain.
  SPP_EXP_FUN SPP_ATTR_HOT auto ScopeLinkageGeneration() -> std::uint64_t;

  /// Record that a scope's place in the scope tree has
  /// changed, retiring everything cached against the old one.
  /// For example, whenever we re-parent a scope, we have to
  /// bump the linkage generation
  SPP_EXP_FUN auto BumpScopeLinkageGeneration() -> void;

  /// A counter that increments whenever something that provides
  /// the type's method set, changes. This is because the abstract
  /// method checking is hot, and not massively fast, so this allows
  /// caching results.
  SPP_EXP_FUN SPP_ATTR_HOT auto TypeStructureGeneration() -> std::uint64_t;

  /// Record either the position in the scope tree changing
  /// (like the scope linkage generation), or if the sup scopes
  /// change (attached during monomorphization)
  SPP_EXP_FUN auto BumpTypeStructureGeneration() -> void;

  /// How many super-scope edits ("Scope::EditSups") have been made; monotonic.
  SPP_EXP_FUN SPP_ATTR_HOT auto SupEditCount() -> std::uint64_t;

  /// A scope's super scopes, as one "GetSupScopes()" answer.
  /// It shares the list with the scope's cache, so the scope
  /// rebuilding its cache - which any lookup made while
  /// iterating can cause - never frees a list a caller still
  /// holds.
  SPP_EXP_CLS class SupScopeList {
    Shared<Vec<Scope*> const> _List;

  public:
    explicit SupScopeList(Shared<Vec<Scope*> const> list) : _List(std::move(list)) {}

    SPP_ATTR_NODISCARD auto begin() const { return _List->begin(); }
    SPP_ATTR_NODISCARD auto end() const { return _List->end(); }
    SPP_ATTR_NODISCARD auto size() const { return _List->size(); }
    SPP_ATTR_NODISCARD auto empty() const { return _List->empty(); }

    operator Vec<Scope*> const&() const { return *_List; }

    /// This list's identity, for a cache to compare: one "GetSupScopes" answer is handed back while no scope on it has
    /// had its super scopes edited ("Scope::EditSups"), and a new list replaces it once one has. The token keeps the
    /// list alive, so an equal token is the same list.
    SPP_ATTR_NODISCARD auto Token() const -> Shared<void const> { return _List; }
  };
}

SPP_EXP_CLS class spp::analyse::scopes::Scope {
public:
  /// The name of the scope; either a identifier ast (functions,
  /// modules), a type identifier ast (classes) or a block
  /// name (wrapped string like "case", "loop", etc). Stored
  /// in a variant.
  ScopeName Name;

  /// The parent scope. Parents own their children, so a raw
  /// reverse-pointer to view the parent. The global scope's
  /// parent will be nullptr.
  Scope *Parent;

  /// The child scopes. These are owned by the parent scope,
  /// and stored as unique pointers to enforce ownership.
  /// Provides an easy way to traverse a scope.
  Vec<Unique<Scope>> Children;

  /// Top level scopes register their associated ast with the
  /// scope, for error reporting. Typically used by functions,
  /// classes and superimpositions. The asts own _Scope will be
  /// this scope.
  Ast *AstNode;

  /// If this is a scope for a type, then the symbol for that
  /// type will be linked into this scope here. This is nullptr
  /// for all other scopes (modules, functions, blocks, etc)
  Shared<TypeSymbol> LinkedTypeSymbol;

  /// If this is a scope for a module, then the symbol for that
  /// module (namespace) will be linked into this scope here.
  /// This is nullptr for all other scopes (types, functions,
  /// blocks, etc)
  Shared<NamespaceSymbol> LinkedNamespaceSymbol;

  /// The tree a global scope is the root of (set by "ScopeTree");
  /// null on every other scope, which reaches it through "Tree".
  ScopeTree *OwningTree = nullptr;

  /// The tree this scope is part of: its global scope's.
  SPP_ATTR_NODISCARD auto Tree() const -> ScopeTree*;

  /// The scope representing the non-generic version of this
  /// scope. If this scope isn't a generic substitution, then it
  /// will point to itself. "Vec[Str]" -> "Vec", etc.
  Scope *NonGnScope;

  /// The memory state of the body this is the outermost scope of
  /// (a function's or a closure's), while the memory check walks it
  /// ("memory_state::BodyFlow").
  mutable Shared<utils::memory_state::FlowState> Flow;

  /// The symbol table holder for the 3 internal tables (type,
  /// variable, namespace), that belong to this scope.
  SymbolTable InternalTable;

  /// The bindings "let"s in this scope declare, in the order they
  /// are written ("RecordLetBinding").
  Vec<Shared<VariableSymbol>> LetBindings;

  /// The recorded bindings ("LetBindings") the walk now in this scope has declared, in the order it declared them
  /// ("DeclareLetBinding"): all of them outside a walk. A binding a later one of its name displaced from the table is
  /// still here, so it is still an owner ("GetOwners").
  Vec<VariableSymbol*> Reached;

  /// Every binding the walk now in this scope has declared, each time
  /// it did, in order (a loop's later pass declares its bindings
  /// again): a stretch of it is what one part of the walk declared
  /// ("drop_utils::TemporaryRegion").
  Vec<VariableSymbol*> Declarations;

  /// The scope of an "and"'s right operand, holding what its left
  /// operand's "is" bound (where the match is known to hold). It is
  /// part of the condition around it, so it holds no temporaries of
  /// its own ("TemporaryHome").
  bool IsOperandScope = false;

  /// How far this scope's super scopes are attached, which is done once. While
  /// matching, a read has what is attached so far ("sup_attachment::Matching").
  /// Not carried by a copy, as a clone is a scope of its own.
  enum class SupsState { kPending, kMatching, kSettled };
  SupsState Sups = SupsState::kPending;

  /// The last "GetSupScopes()" answer and the "SupEditCount" its walk started at. The walk is the transitive
  /// super-scope graph - 29 nodes per call, measured, 4.9M node visits over a std build - and the answer stands while
  /// no scope on it (this one included) has been edited since: a newly reachable scope is reached only through an
  /// edited one. Left out of the copy constructor's list, so a clone starts with none: it has a graph of its own.
  /// Shared, so a rebuild leaves the answers already handed out intact.
  mutable Shared<Vec<Scope*> const> _SupScopesCache;
  mutable std::uint64_t _SupScopesGen = 0;

  /// Whether that walk met a scope still being matched, so has to be made again
  /// for each reader to be noted.
  mutable bool _SupScopesHalf = false;

  /// "HeadTypeId", once it keys resolved. Not copied: a copy (a "sup" block's instance) keys its head under its
  /// own bindings.
  mutable TypeId _HeadTypeId = nullptr;

  /// A closure's outer scope is re-parented to its module, so its body reaches nothing of the function it is written
  /// in but what it captures ("ClosureExpressionAst"); this is where it was written, for what still means the same
  /// inside it ("FindEnclosingSelfType"). Null elsewhere. Not copied: a copy is placed by whoever makes it.
  Scope *LexicalParent = nullptr;

  /// A default value's own scope ("default_values"): what is
  /// written in it is run by the calls and object initializers
  /// that leave the value out, wherever they are.
  bool IsDefaultValue = false;

  /// The node that opened this scope ("Ast::GetNodeId"), 0 for none: what "ScopeManager::ScopeOf" finds it by. Not
  /// copied: an instantiation's body opens its own.
  std::uint32_t OpenedBy = 0;

  /// Called with a scope whose super scopes are not settled yet,
  /// before they are read ("GetDirectSupScopes", the one door the
  /// reads go through), from when every "sup" block is known
  /// ("sup_attachment::StartReading") until the scope tree is
  /// destroyed: it attaches them first, or notes that they were read
  /// half matched. It can run from the middle of
  /// any analysis (keying a type, a lookup inside a qualified name),
  /// so it starts from a clean context of its own.
  inline static Func<void(Scope const &)> OnSupScopesRead;

  /// "DirectSupScopes", attached first if they are not yet
  /// ("OnSupScopesRead"): what every read of the super-scope graph
  /// reaches them through.
  SPP_ATTR_NODISCARD auto GetDirectSupScopes() const -> Vec<Scope*> const& {
    if (Sups != SupsState::kSettled and OnSupScopesRead) { OnSupScopesRead(*this); }
    return _DirectSupScopes;
  }

  /// "DirectSupScopes" as they stand, not attached first: for the attachment itself.
  SPP_ATTR_NODISCARD auto DirectSupScopesAsIs() const -> Vec<Scope*> const& { return _DirectSupScopes; }

  /// Changes with each edit of the direct super scopes ("EditSups").
  SPP_ATTR_NODISCARD auto SupsVersion() const -> std::uint64_t { return _SupsVersion; }

  /// The one way the direct super scopes change: "edit" is given the list, and the edit is recorded (this scope's
  /// version, and "TypeStructureGeneration"), so every "GetSupScopes" answer reaching this scope is rebuilt.
  auto EditSups(FuncRef<void(Vec<Scope*> &)> edit) -> void;

  Scope(
    ScopeName name,
    Opt<Scope&> parent,
    Opt<Ast&> ast = Nullopt,
    Opt<ErrorFormatter&> error_formatter = Nullopt);

  /// A copy of "other" and of its descendants "depth" levels down: 0 copies it alone, 1 its children too, and so on
  /// (all of them by default, which makes it the copy constructor). The copies share "other"'s symbol objects,
  /// except the top "own_depth" levels (0: none), which take their own of each symbol a substitution rewrites
  /// ("DeepCopyFrom"): an instantiation substitutes into those, and must not rewrite the template's.
  Scope(
    Scope const &other, std::size_t depth = std::numeric_limits<std::size_t>::max(), std::size_t own_depth = 0);

  ~Scope();

  /// Create a new global scope for the scope manager. This is
  /// only called once at the compile start. The global scope has
  /// no parent or corresponding ast. It is the root node of all
  /// modules. There is a corresponding (unused) global namespace
  /// symbol too, for uniform scope setup.
  /// Todo: in the future, we might allow a "::" prefix like c++
  static auto NewGlobal(Module const &mod) -> Shared<Scope>;

  /// Get the error formatter for this scope. This is either the
  /// dedicated formatter attached to this scope, or an ancestral
  /// formatter, which will use the same token set (same module).
  SPP_ATTR_NODISCARD auto GetErrorFormatter() const -> ErrorFormatter*;

  /// Whether this scope is inside a template: it, or a scope around
  /// it, declares a generic parameter with no binding (an unbound
  /// type or comp parameter). Nothing written there that depends
  /// on one has a value yet; an instantiation's scopes bind them.
  SPP_ATTR_NODISCARD auto IsInTemplate() const -> bool;

  /// One generic binding in scope ("BoundGns"): the parameter it binds (0 when none is recorded), its own symbol (a
  /// type binding or a comp one), and its identity read from the scope asked.
  struct BoundGn {
    std::uint64_t ParamId = 0;
    TypeSymbol const *Type = nullptr;
    VariableSymbol const *Comp = nullptr;
    GnId Value;
  };

  /// Every generic binding this scope and its ancestors hold, each name once (the nearest), outermost declaration
  /// first: a "sup" block's generics before a method's own.
  SPP_ATTR_NODISCARD auto BoundGns() const -> Vec<BoundGn>;

  /// Add a variable symbol into the scope, inserting it into the
  /// internal variable table within the main symbol table.
  auto AddVarSymbol(Shared<VariableSymbol> const &sym) -> void;

  /// Add a variable symbol into the scope, inserting it into the
  /// internal variable table within the main symbol table, and
  /// additionally check for a conflict.
  auto AddVarSymbolCheckConflict(Shared<VariableSymbol> const &sym) -> void;

  /// Add a type symbol into the scope, inserting it into the
  /// internal type table within the main symbol table.
  auto AddTypeSymbol(Shared<TypeSymbol> const &sym) -> void;

  /// Add a type symbol into the scope, inserting it into the
  /// internal type table within the main symbol table, and
  /// additionally check for a conflict.
  auto AddTypeSymbolCheckConflict(Shared<TypeSymbol> const &sym) -> void;

  /// Add a namespace symbol into the scope, inserting it into
  /// the internal namespace table within the main symbol table.
  auto AddNsSymbol(Shared<NamespaceSymbol> const &sym) -> void;

  /// Remove a variable symbol into the scope, deleting it from
  /// the internal variable table within the main symbol table.
  auto RemVarSymbol(IdentifierAst const &sym_name) -> Shared<VariableSymbol>;

  /// Record a binding a "let" in this scope declared in analysis, in the order
  /// they are written. Created from the "let" and "is" asts, and cleared at the
  /// end of a scope.
  auto RecordLetBinding(Shared<VariableSymbol> const &sym) -> void;

  /// Put a recorded binding under its name, where the walk reaches its declaration, and note it as reached
  /// ("Reached").
  auto DeclareLetBinding(Shared<VariableSymbol> const &sym) -> void;

  /// The scope a hidden temporary made here lives in: this one, or
  /// the nearest around it that is not a logical operator's right
  /// operand's ("IsOperandScope"), so the condition it is part of
  /// ends it.
  SPP_ATTR_NODISCARD auto TemporaryHome() -> Scope*;

  /// Declare bindings an "is" made where its match is known to hold,
  /// on entering the scope that holds them (an "and"'s right operand,
  /// the body a condition leads into), in every walk.
  auto DeclareBoundWhenTrue(Vec<Shared<VariableSymbol>> const &bindings) -> void;

  /// Take every recorded "let" binding out of the table, for a
  /// walk entering the scope: each "let" declares its own again
  /// where it is written, once its value is done. So a name means
  /// the binding written before the point reading it, never one
  /// written after ("let x = x + 1", or a "ret" above a "let").
  auto HideLetBindings() -> void;

  /// Put every recorded "let" binding back, for a walk leaving the
  /// scope: outside a walk of it, a scope reads as analysis left it,
  /// each name meaning the binding last declared, an "is" binding
  /// only where nothing else has its name (it is over by its
  /// statement's end). A name something else holds now (a symbol
  /// a later stage added) is left alone.
  auto RevealLetBindings() -> void;

  /// Take a binding off the record: one declared up front by what
  /// owns the scope (a parameter, a closure's capture), through a
  /// "let" that no walk reaches in the body, so never hidden.
  auto UnrecordLetBinding(IdentifierAst const &name) -> void;

  /// Remove a type symbol into the scope, deleting it from
  /// the internal type table within the main symbol table.
  auto RemTypeSymbol(TypeIdentifierAst const &sym_name) -> Shared<TypeSymbol>;

  /// Get all the variable symbols from the internal variable
  /// table unrolled into a vector.
  SPP_ATTR_NODISCARD auto GetAllVarSymbols(
    bool exclusive = false, bool sup_scope_search = false) const -> Vec<VariableSymbol*>;

  /// Every symbol this scope's own variables are held by where the walk has got to, each once: the table's (what
  /// the scope declares up front, and the bindings reached that still hold their name), then the bindings reached
  /// that a later one of the same name displaced. What must be dead when the scope ends is read off these, not off
  /// the table, which holds one symbol per name.
  SPP_ATTR_NODISCARD auto GetOwners() const -> Vec<VariableSymbol*>;

  /// Get all the type symbols from the internal type table
  /// unrolled into a vector.
  SPP_ATTR_NODISCARD auto GetAllTypeSymbols(
    bool exclusive = false, bool sup_scope_search = false) const -> Vec<TypeSymbol*>;

  /// Get all the namespace symbols from the internal namespace
  /// table unrolled into a vector. A namespace has no super scopes
  /// to search.
  SPP_ATTR_NODISCARD auto GetAllNsSymbols(
    bool exclusive = false) const -> Vec<NamespaceSymbol*>;

  /// Check if a variable symbol with a given name is present
  /// in the internal variable symbol table.
  SPP_ATTR_NODISCARD auto HasVarSymbol(
    Opt<IdentifierAst const&> sym_name, bool exclusive = false) const -> bool;

  /// Check if a namespace symbol with a given name is present
  /// in the internal namespace symbol table.
  SPP_ATTR_NODISCARD auto HasNsSymbol(
    Opt<IdentifierAst const&> sym_name, bool exclusive = false) const -> bool;

  /// Query the internal variable symbol table to get a symbol
  /// with a matching name, checking ancestor scopes and super
  /// scopes if configured too. A name a "use" brought in is
  /// followed to what it names, except by an exclusive lookup,
  /// which finds what the scope itself declares: the import.
  SPP_ATTR_NODISCARD SPP_ATTR_HOT auto FindVarSymbol(
    Opt<IdentifierAst const&> sym_name, bool exclusive = false, bool sup_scope_search = true) const -> VariableSymbol*;

  /// "FindBoundTypeSymbolById" for a comp parameter named somewhere else ("IdentifierAst::StampedCompId"): what it
  /// means here ("_CanonVar"). Null for an identity that is not a parameter, or one no parameter is registered under;
  /// "FindVarSymbol" then looks the name up as it does any other variable's.
  SPP_ATTR_NODISCARD auto FindBoundVarSymbolById(
    CompId written) const -> VariableSymbol*;

  /// Split the expression into its parts by postfix member
  /// accessing, and move leftwards towards the outermost
  /// part. For "a.b.c", it would be "a". Then get the symbol
  /// for the outermost part by querying the variable table.
  SPP_ATTR_NODISCARD auto FindVarSymbolOutermost(
    Ast const &expr) const -> Pair<VariableSymbol*, Scope const*>;

  /// Query the internal type symbol table to get a symbol
  /// with a matching name, checking ancestor scopes and super
  /// scopes if configured too. What a type qualifies ("A::B") is
  /// looked for in that type and its super scopes alone.
  SPP_ATTR_NODISCARD SPP_ATTR_HOT auto FindTypeSymbol(
    Opt<TypeAst const&> sym_name, bool exclusive = false, bool sup_scope_search = true) const -> TypeSymbol*;

  /// What a type id reads as in this scope, if found. Find the
  /// symbol normally, and canon it into this scope.
  SPP_ATTR_NODISCARD auto FindBoundTypeSymbolById(
    TypeId type_id) const -> TypeSymbol*;

  /// The "Self" symbol this scope sees ("FindTypeSymbol" of
  /// "Self"): the class, "sup" block or alias it stands for is
  /// behind it.
  SPP_ATTR_NODISCARD auto FindSelfSymbol(
    bool exclusive = false) const -> TypeSymbol*;

  /// "FindTypeSymbol" for a type's head, its generic arguments
  /// stripped ("Vec" for "Vec[Str]" or "&Vec[Str]"): the template
  /// a name instantiates, or what a name without arguments names.
  SPP_ATTR_NODISCARD auto FindHeadSymbol(
    TypeAst const &type, bool exclusive = false) const -> TypeSymbol*;

  /// Query the internal namespace symbol table to get a symbol
  /// with a matching name, checking ancestor scopes and super
  /// scopes if configured too.
  SPP_ATTR_NODISCARD SPP_ATTR_HOT auto FindNsSymbol(
    Opt<IdentifierAst const&> sym_name, bool exclusive = false) const -> NamespaceSymbol*;

  /// An identity as written, read here: each type parameter it
  /// names replaced by what this scope binds it to (found by the
  /// parameter's identity, "CanonType"), each comp parameter by its
  /// bound value's identity. What this scope leaves unbound stays.
  SPP_ATTR_NODISCARD auto ReadIn(
    TypeId written) const -> TypeId;

  /// What a written type held back is, read here: the identity it was
  /// recorded as ("comp_generics::IsPending"), its values worked out once they
  /// can be. Null for any other type.
  SPP_ATTR_NODISCARD auto HeldBackIdOf(TypeAst const &type) const -> TypeId;

  /// "ReadIn" for a comp value's identity: each comp parameter it
  /// names replaced by its bound value's identity here.
  SPP_ATTR_NODISCARD auto ReadCompIn(
    CompId written) const -> CompId;

  /// The identity of a list of generic arguments, read from this
  /// scope: each argument's name and what it resolves to - a
  /// parameter's "ParamId", a symbol, a bound or literal value -
  /// rather than how it is spelled. A function's instantiations
  /// are filed under it; a type's under "InstanceIdOf".
  SPP_ATTR_NODISCARD auto ArgsIdOf(
    Span<Unique<GenericArgumentAst> const> args, Opt<GenericParameterGroupAst const&> params = Nullopt) const -> TypeId;

  /// The identity of a type pack's list ("PackIdOf") from the types
  /// written as its elements, read from this scope: an element that
  /// is itself a bound pack ("Ts" where "Ts" is "S32, Bool") is
  /// spliced in. An unresolved element is keyed by its spelling.
  SPP_ATTR_NODISCARD auto PackIdOfElements(
    Vec<TypeAst const*> const &elems) const -> TypeId;

  /// Create a type id for a type and its arguments, handling
  /// the variant case specially too. This builds an "instantiation"
  /// for a type, as a type id.
  SPP_ATTR_NODISCARD auto InstanceIdOf(
    TypeSymbol const &named, Span<Unique<GenericArgumentAst> const> args,
    Opt<GenericParameterGroupAst const&> params = Nullopt) const -> TypeId;

  /// Get the type symbol of a type id, by getting its generic
  /// parameter id and looking that up into a symbol.
  SPP_ATTR_NODISCARD SPP_ATTR_HOT auto FindTypeSymbolById(TypeId id) const -> TypeSymbol*;

  /// Get a type ast for the type id. This reverse lookup is
  /// used after the type id has been used for comparisons,
  /// inference, etc, and we just need the final output of what
  /// it represents.
  SPP_ATTR_NODISCARD auto TypeAstOf(TypeId id) const -> Shared<TypeAst>;

  /// Get an expression ast for the comp id. This reverse lookup
  /// is used after the comp id has been used for comparisons,
  /// inference, etc, and we just need the final output of what
  /// it represents.
  SPP_ATTR_NODISCARD auto CompAstOf(CompId id) const -> Unique<ExpressionAst>;

  /// A comp value folded to its literal here ("CompIdOf", then
  /// "CompAstOf"), when it folds to a value all the way down
  /// ("IsValueCompId": a literal, or a pack of them, "cmp ..ns"
  /// being a tuple of values). Null when it does not: it names
  /// an unbound parameter, a constant that cannot be read, or
  /// something opaque, or an operation does not fold.
  SPP_ATTR_NODISCARD auto FoldedCompAstOf(ExpressionAst const &value) const -> Unique<ExpressionAst>;

  /// What a type, which is allowed to be unresolved, resolves
  /// to here. TypeIdOf will return nullptr for an unresolved
  /// type, as almost every context wants that. This is a
  /// bypass, allowing interning over an unresolved type.
  SPP_ATTR_NODISCARD auto PartialTypeIdOf(TypeAst const &type) const -> TypeId;

  /// What a type resolves to here, interned: equal for two
  /// types exactly when they are one type, or null when any
  /// part of the type does not resolve.
  SPP_ATTR_NODISCARD SPP_ATTR_HOT auto TypeIdOf(TypeAst const &type) const -> TypeId;

  /// The identity of the type this scope's declaration names ("sup [T] Vec[T]"'s "Vec[T]"), keyed here ("TypeIdOf"),
  /// once: a sup block's pattern is read for every class it is attached to and every call through it. Kept only once
  /// it keys resolved.
  SPP_ATTR_NODISCARD auto HeadTypeId() const -> TypeId;

  /// What an expression resolves to here, interned. Handles
  /// comp folding to intern the expression.
  SPP_ATTR_NODISCARD auto CompIdOf(ExpressionAst const &value) const -> CompId;

  /// The "TypeId" of a type already resolved to "sym" - what
  /// a "TypeRef" is one type with.
  SPP_ATTR_NODISCARD auto TypeIdOfSymbol(TypeSymbol const &sym) const -> TypeId;

  /// "TypeIdOfSymbol" for a comp generic: the identity of
  /// the value it is bound to, else of the parameter itself.
  SPP_ATTR_NODISCARD auto CompIdOfSymbol(VariableSymbol const &sym) const -> CompId;

  /// The difference in depth between 2 scopes, based on how
  /// close they are in the sup-scope chain. This is not a
  /// function to determine based on namespace/module depth.
  auto DepthDiff(Opt<Scope const&> scope) const -> sys::ssize_t;

  /// A list of ancestor scopes of this scope, by checking the
  /// parent scope until it's nullptr, ie we are in the global
  /// scope.
  SPP_ATTR_NODISCARD auto GetAncestors() const -> Vec<Scope const*>;

  /// Whether this scope is "outer" or inside it ("GetAncestors" holds it), found without building the list.
  SPP_ATTR_NODISCARD auto IsWithin(Scope const &outer) const -> bool;

  /// The names of the namespaces this scope is in, itself included, outermost first: what a qualified name is
  /// written with ("std::never"). Blocks, types and the global scope name none.
  SPP_ATTR_NODISCARD auto NsPath() const -> Vec<IdentifierAst const*>;

  /// The parent module is the scope that is the closest module
  /// scope to the current scope, in the ancestor chain.
  SPP_ATTR_NODISCARD auto GetParentModule() -> Scope*;
  SPP_ATTR_NODISCARD auto GetParentModule() const -> Scope const*;

  /// The top level parent module is the scope that is a direct
  /// child of the global scope, furthest away from this scope
  /// in the ancestor chain. Needed for "!package" checks.
  SPP_ATTR_NODISCARD auto GetTopLevelParentModule() -> Scope*;
  SPP_ATTR_NODISCARD auto GetTopLevelParentModule() const -> Scope const*;

  /// The enclosing self type is the type that "Self" represents
  /// when used in this scope.
  SPP_ATTR_NODISCARD auto FindEnclosingSelfType() const -> Shared<TypeAst>;

  /// A recursively searched list of sup scopes that forms the
  /// entire tree of externally applied inheritance. This includes
  /// the "cls" type scopes, and the "sup" superimposition scopes,
  /// of all superimpositions. Uses a cache that a generation bump
  /// can refresh.
  SPP_ATTR_NODISCARD SPP_ATTR_HOT auto GetSupScopes() const -> SupScopeList;

  /// The namespace scope "parts" names from here ("a::b::c" as
  /// "a", "b", "c"): the first is looked up outwards from here,
  /// and each after it only in the one before.
  SPP_ATTR_NODISCARD auto FindNsScope(Span<IdentifierAst const* const> parts) const -> Scope const*;

  /// "FindNsScope" for a postfix chain of static member
  /// accesses ("a::b::c"), read outermost first.
  SPP_ATTR_NODISCARD auto FindNsScope(ExpressionAst const &postfix_ast) const -> Scope const*;

  /// Convert the name of the scope into a string, using the
  /// visitor pattern on the possible variant member scope names.
  SPP_ATTR_NODISCARD auto NameAsString() const -> Str;

  /// Clear the map of opaque comp values recorded as they were
  /// keyed. They are freed in the cleanup process.
  static auto ClearOpaqueCompValues() -> void;

  /// The identity of what an opaque key ("CompKey::Part::Opaque") stands for once "subst" is applied: its expression
  /// read with it, keyed where it was first.
  static auto SubstituteOpaque(CompId id, GenericSubst const &subst) -> CompId;

private:
  /// The sup-scopes directly attached to this type, changed only through "EditSups". To recursively find the super
  /// scopes, use "GetSupScopes()".
  Vec<Scope*> _DirectSupScopes;

  /// The "SupEditCount" this scope's "_DirectSupScopes" were last edited at (0: never).
  std::uint64_t _SupsVersion = 0;

  /// What a type symbol, resolved somewhere else, means from this
  /// scope; typically for generic parameters.
  SPP_ATTR_NODISCARD SPP_ATTR_HOT auto _CanonType(TypeSymbol &sym) const -> TypeSymbol*;

  /// What this scope binds each of "params" to, as a substitution
  /// ("ReadIn", "ReadCompIn"); one left unbound, or bound to itself,
  /// is left out.
  SPP_ATTR_NODISCARD auto _BindingsOf(TypeIdParams const &params) const -> GenericSubst;

  /// What a variable symbol, resolved somewhere else, means from
  /// this scope; typically for generic parameters.
  SPP_ATTR_NODISCARD auto _CanonVar(VariableSymbol &sym) const -> VariableSymbol*;

  /// The nullable error formatter for this scope. Uses the parent
  /// module's error formatter if this is nullptr - same token set.
  ErrorFormatter *_ErrorFormatter;
};
