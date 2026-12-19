# Functions

A function declaration defines a callable symbol, its parameter interface, an
optional return type, and an executable body.

```quxlang
::clamp FUNCTION(@value I32, @minimum I32, @maximum I32): I32
{
  IF (value < minimum)
  {
    RETURN minimum;
  }
  IF (value > maximum)
  {
    RETURN maximum;
  }
  RETURN value;
}
```

An ordinary function declaration always has a body. Signature-only functions
occur in interfaces and generic surfaces, while external declarations use
`EXTERN_PROCEDURE`.

## Definitions

**Function**: A function is a section of code declared with the `FUNCTION` keyword.
**Functum**: A functum is a collection of 1 or more functions defined in same symbol. For example, two separate `::squareroot` _functions_ declared for `F32` and `F64` inputs comprise a single unified _functum_.
**Functanoid**: The concrete instantiation of a function applied to specific argument types. Functions can have formal parameters with  so-called _temploidic types_, such as `AUTO`, in which case a single _function_ can have multiple associated _functanoids_.
**Procedure**: A unit of generated machine code which is executable. It's possible for a single _functanoid_ to have multiple associated _procedures_, such as with and without AVX512.

## Execution modes

A `FUNCTION` declaration without an execution suffix uses `SYNC`. An
`AUTOASYNC` declaration accepts an omittable named `CONTROLLER` parameter with
a deduced reference type. A specialization without a controller executes
synchronously. A specialization with a controller executes as a coroutine and
uses the controller's call and completion protocol.

| Suffix | Controller parameter |
| --- | --- |
| `AUTOASYNC` | Optional deduced controller reference. |
| `SYNC` | No implicit execution controller. |
| `ASYNC` | Required deduced controller reference. |
| `ASYNC(controller_type)` | Required controller value of type `controller_type`. |
| `ASYNC(controller_type &)` | Required mutable reference to `controller_type`. |

An explicit reference type such as `ASYNC(CONST& controller_type)` constrains
the controller's qualification. The suffix precedes the return annotation.
Constructors and destructors may explicitly use `AUTOASYNC`. A virtual
declaration requires a concrete controller type when declared `ASYNC`.
Interface and generic slots require
`SYNC` or `ASYNC` with a concrete controller type. The compiler currently
rejects native dynamic dispatch of asynchronous slots because it requires an
erased coroutine frame representation.

`HAVE_ARGUMENT(CONTROLLER)` tests whether the controller is bound in the
current specialization. A `STATIC_IF` can guard operations such as `AWAIT`
that require a coroutine context. `CONTROLLER` is reserved for the implicit
execution parameter. Awaiter hooks and frame drivers accept their explicit
controller operands as `@CO_CONTROLLER`.

```quxlang
::read_byte FUNCTION(@source MUT& byte_source) AUTOASYNC: BYTE
{
  STATIC_IF(HAVE_ARGUMENT(CONTROLLER)) {
    AWAIT(source.ready());
  }
  RETURN source.read();
}
```

Generated `SERIALIZE` and `DESERIALIZE` overloads support synchronous and
controller-driven execution. They use the iterator's ordinary increment and
dereference operations. A user-supplied overload suppresses generation for
that operation. A user overload declared `AUTOASYNC` supports both execution
modes.

## Synchronous blocks

A `SYNC { ... }` statement introduces a lexical scope. Calls in the block use
synchronous overload resolution and bypass the enclosing coroutine's call
hooks. Local construction and cleanup use synchronous operations. Nested
blocks inherit synchronous execution. The enclosing coroutine's controller
parameter remains in scope.

`GO`, `AWAIT`, and `YIELD` require a coroutine execution context and are
unavailable inside a `SYNC` block. An explicit `ON(controller) RUN` can submit
work to a controller. A `RETURN` from the block completes the enclosing
function through its usual completion protocol.

## Calls in coroutines

The controller's optional
`CO_FUNCTUM_CALL(@FUNCTUM binding, @ARGUMENTS arguments)` hook intercepts ordinary
call expressions before overload resolution. The hook takes precedence over
`CO_FUNCTION_CALL` and `CO_COROUTINE_CALL`. It receives the complete callable
binding and the evaluated argument pack. The binding retains a bound receiver
and its virtual dispatch behavior. A receiver supplied separately from the
callable binding appears as `RECEIVER` in the pack. An explicitly specialized
callable retains its specialization. The binding retains the original caller's lexical access for overload selection, capture and invocation. A hook cannot use that binding to access a declaration that the original caller could not access.
The hook can inspect and select overloads, change arguments, select a child
controller, or replace the invocation. The original arguments do not need to
match an overload. The hook supplies any implicit controller argument required
by its selected target.
Coroutine invocations that otherwise use `CO_COROUTINE_CALL`, including
overloaded operator invocations, also use this hook.
Forwarding a bound callable to `CO_COROUTINE_CALL` transfers the receiver
to the `RECEIVER` field of its argument pack.

`CO_FUNCTUM_CALL` executes as a synchronous `FUNCTION` and returns an awaitable.
The coroutine implicitly awaits that result through `CO_AWAIT`. The awaiter's
result determines the call expression's value and reference category. Each
explicit argument expression executes once, and argument temporaries and operands passed by reference survive the await. An inherited hook participates in interception. A
present hook with an incompatible or inaccessible signature is a compilation error.
Lifecycle operations, synchronous compiler-generated operations, `BIND_CALL`,
`RUN`, `GO`, and synchronous hook bodies use their respective invocation protocols.

`SUSPEND_NEVER#T` is a compiler builtin. An ordinary call returning this type produces a wrapper that can be passed by value and participates in overload resolution as `SUSPEND_NEVER#T`. The expression `SUSPEND_NEVER(val)` deduces the payload from the value type of `val`. In a function declared to return `SUSPEND_NEVER#T`, `RETURN SUSPEND_NEVER(val);` initializes the declared payload type. For example, an integer literal can initialize an `I32` payload. `IS_SUSPEND_NEVER(DECLTYPE(val))` tests whether the declared type is a specialization of the builtin.

An owned wrapper contains one payload of type `T`. A reference payload refers to the original object, and `SUSPEND_NEVER#VOID` has no payload.

`UNWRAP(wrapper)` consumes an owned wrapper and transfers its payload without invoking a copy or move constructor. `wrapper.UNWRAP()` references the payload of a value wrapper with the receiver's qualification. For a reference payload, both forms return the original reference. A direct cast, such as `wrapper AS I32`, obtains the value. Awaiting an immediate result delivers the payload without a suspension point. Eligible cooperative cancellation checks run before the call hook and after delivery. Construction, mandatory cleanup and completion delivery retain their shielding.

When `CO_FUNCTUM_CALL` is absent, the following rules apply.

An ordinary function call expression in a coroutine can be intercepted by the
controller's optional `CO_FUNCTION_CALL(@FUNCTION descriptor, @ARGUMENTS arguments)`
hook. Overload resolution selects the function before interception. The hook
receives the selected descriptor and the evaluated argument pack, returns an
awaitable, and executes as a synchronous `FUNCTION`. The coroutine implicitly
awaits that result through `CO_AWAIT`. The awaiter's result determines the call
expression's value and reference category.

Each explicit argument expression executes once. The descriptor retains a bound
receiver, including its virtual dispatch behavior. Parameter conversions and
default argument evaluation occur when the hook invokes or captures the
descriptor. The hook can defer the invocation or replace its result. Argument
temporaries and operands passed by reference remain alive through the await.

A controller without `CO_FUNCTION_CALL` executes ordinary function calls directly.
A present hook with an incompatible signature is a compilation error. Compiler
protocol calls and lifecycle operations retain their own invocation rules.
Bindings containing coroutine overloads use `CO_COROUTINE_CALL`; `RUN` and `GO`
use `CO_RUN` and `CO_GO` respectively.

## Exception contract

Ordinary functions may propagate exceptions. The `NOEXCEPT` modifier requires
exception handling to complete before control leaves the callable:

```quxlang
::fallback_value FUNCTION() NOEXCEPT: I32
{
  TRY
  {
    THROW 17 AS I32;
  }
  CATCH error CONST& I32
  {
    RETURN error;
  }
  RETURN 0;
}
```

An escaping exception terminates execution at this boundary; an outer caller
cannot catch it. See [Exception Handling](exceptions.md#cleanup-and-noexcept)
for local handling, cleanup, and constexpr behavior.

`NOEXCEPT_IF(condition)` applies the same exception boundary when `condition`
evaluates to `TRUE`. A `FALSE` condition permits exception propagation. The
condition must be a constant expression accepted as `BOOL` and is evaluated in
the selected function's context, including template arguments and deduced
parameter types.

```quxlang
::exchange FUNCTION(@left MUT& AUTO(t), @right MUT& AUTO(t))
NOEXCEPT_IF(IS_NOEXCEPT_SWAPPABLE(t))
{
  left <-> right;
}
```

The exception specification follows the parameter list and precedes `ENABLE_IF`,
the return type, constructor delegates, and the body. A declaration accepts one
exception specification. Duplicate specifications and combinations of `NOEXCEPT`
and `NOEXCEPT_IF` are invalid. The evaluated specification determines the
`NOEXCEPT` qualification of a procedure pointer formed from the function.
An invalid condition is a compilation error. Destructors are implicitly
non-throwing; an explicit `NOEXCEPT_IF(FALSE)` disables that implicit contract.

## Function entry alignment

The `HINT_CODE_ALIGN(bytes)` suffix requests a byte alignment for the native
entry point of a function definition. The suffix appears after the parameter
list and before `ENABLE_IF` or the return type. A definition accepts at most
one entry alignment. An interface method can specify the hint when it supplies
a default body.

```quxlang
::sum TEMPLATE(@alignment VALUE SZ)
  FUNCTION(@left U32, @right U32) HINT_CODE_ALIGN(alignment) NOEXCEPT: U32
{
  RETURN left + right;
}
```

The compiler evaluates the operand for each instantiation. The value must be
a power of two from 1 through 2,147,483,648. A value of 1 requests the default
alignment. The hint has no effect on overload selection, procedure pointer
types, or constant evaluation.

The LLVM backend attaches the alignment to the function definition. Native
code placement depends on the target and the linker. Inlining can eliminate
the separate entry point. The position of a loop within the function also
depends on the instructions that precede the loop. A `LOOP HINT_CODE_ALIGN(bytes)`
clause requests alignment for that loop independently.

## Named parameters

`@api_name Type` declares a named parameter. The API name is written explicitly
at multi-argument call sites and is also the default local name:

```quxlang
::divide FUNCTION(@numerator I32, @denominator I32): I32
{
  RETURN numerator / denominator;
}

VAR result I32 := divide(@numerator 20, @denominator 4);
```

`@api_name:local_name` gives the body a different local spelling without
changing the call interface:

```quxlang
::offset FUNCTION(@value:v I32, @amount:d I32): I32
{
  RETURN v + d;
}
```

`@ARG` is the conventional name for a one-argument interface. A call with one
bare argument binds it to `@ARG`:

```quxlang
::twice FUNCTION(@ARG I32): I32
{
  RETURN ARG * 2;
}
ASSERT(twice(6) == 12);
```

The bare form is limited to exactly one argument. Other calls write every named
argument as `@name expression`.

## Positional parameters

`%local_name Type` declares a positional parameter:

```quxlang
::sum_pair FUNCTION(%left I32, %right I32): I32
{
  RETURN left + right;
}

ASSERT(sum_pair(% [4, 5]) == 9);
```

`%IGNORED Type` consumes one positional argument without introducing a local
name. Positional arguments are passed in `% [...]` groups. A signature may mix
named and positional parameters; argument mapping uses the named API names and
the source order of positional formals independently.

## Variadic positional parameters

`%...name Type` consumes the remaining positional values as a pack.
`%...IGNORED Type` accepts the pack without naming it.

Only one positional pack is permitted, and no ordinary positional parameter
may follow it. Pack element types are checked or deduced as described in
[Variadic Packs](variadic-packs.md).

## Keyword argument capture

A final `@KWARGS ...` parameter captures unmatched named arguments in a
pack. `@KWARGS:options ...` names the local pack `options`. An empty capture
is valid, and the fields preserve supplied argument types. Pack inspection,
`FUSE`, and `FISSION` operate on the capture. `FORWARD PACK(options) TO callable`
consumes the capture and supplies its fields as call arguments. The spelling
`@...` is not accepted. See [Packs](packs.md) for the complete capture rules.

Named pack parameters such as `@funcs ...` and `@args ...` each accept one
explicitly supplied pack. Multiple named pack parameters can appear in the
same declaration. Their arguments bind before unmatched arguments enter
`KWARGS`:

```quxlang
::apply FUNCTION(@funcs ..., @args ..., @KWARGS ...): I32
{
  VAR callback EMIT FIELD("callback") FROM (funcs);
  RETURN FORWARD PACK(args) TO callback;
}
```

The reserved arguments `THIS`, `RETURN`, and `CONTROLLER` cannot be captured by
a named argument pack. A `CONTROLLER` argument binds the execution parameter of
an `AUTOASYNC` or `ASYNC` overload.

## Parameter types and access

Value parameters initialize a local parameter object. Reference types express
access to the caller's object:

- `CONST& T` permits reads;
- `MUT& T` permits reads and writes;
- `WRITE& T` is a pure output destination that the callee must initialize
  before reading;
- `TEMP& T` binds the temporary-value category;
- `AUTO& AUTO` deduces a reference and its qualifier.

Pointer and procedure types are ordinary parameter types. `AUTO`, `AUTO(name)`,
and composite patterns make the function deduced for the concrete call; see
[Type Queries and Deduction](type-queries-and-deduction.md) and
[Overload Resolution](overload-resolution.md).

## Default arguments

`DEFAULT(expression)` follows the parameter type:

```quxlang
::increase FUNCTION(@value I32, @amount I32 DEFAULT(1)): I32
{
  RETURN value + amount;
}
```

Omitted parameters with defaults are initialized at the call. Missing required
parameters make the function non-viable. Full declaration-context and overload
rules are on [Default Arguments](default-arguments.md).

## Omittable parameters

`OMITTABLE` follows a parameter type and permits omission without a default.
It applies to named parameters and trailing positional parameters. A parameter
with `OMITTABLE` cannot also declare `DEFAULT(...)`.

```quxlang
::adjust FUNCTION(@ARG:value I32, @amount:delta I32 OMITTABLE): I32
{
  STATIC_IF(HAVE_ARGUMENT(delta)) {
    RETURN value + delta;
  }
  RETURN value;
}
```

`HAVE_ARGUMENT` takes the local parameter name, including when a named
parameter has a separate public name. It produces a compile-time `BOOL`.
A supplied argument and an argument initialized by `DEFAULT(...)` both
produce `TRUE`. An omittable parameter that receives no value produces
`FALSE`.

An omitted parameter remains in lexical scope and shadows an outer declaration
with the same name. An attempt to read the parameter or inspect it with
`TYPEOF` diagnoses the omission. An omitted parameter occupies no runtime
argument slot. A lambda can test the presence of an enclosing parameter
without capturing its value.

## Return type

The return type follows `:` after the parameter list and any `ENABLE_IF`:

```quxlang
::absolute FUNCTION(@ARG:value I32): I32
{
  IF (value < 0)
  {
    RETURN 0 - value;
  }
  RETURN value;
}
```

Omitting `: Type` declares a `VOID` function. `AUTO` and other type patterns can
deduce the result from value-returning paths. Every reachable exit must satisfy
the selected result contract. See [`RETURN` Statements](return-statements.md).

An ordinary function can return a static type or callable binding. The binding's
identity forms part of the return type. The function executes normally, including
its side effects, while a binding without a runtime value requires no runtime
return storage. Return paths must agree on the binding's identity.

## Overloads and `ENABLE_IF`

Several declarations may share a name when their callable signatures differ:

```quxlang
::width FUNCTION(@ARG I32): I32
{
  RETURN 32;
}
::width FUNCTION(@ARG I64): I32
{
  RETURN 64;
}
```

Parameter binding, type adaptation, template deduction, candidate priorities,
and `ENABLE_IF` determine the selected declaration. `ENABLE_IF(condition)` is
written after the parameter list and before the return type:

```quxlang
::small_width FUNCTION(@ARG AUTO(value_type))
ENABLE_IF(BITS(value_type) < 32 AS I32): I32
{
  RETURN BITS(value_type) AS I32;
}
```

Its condition is evaluated for the concrete candidate instantiation. See
[Overload Resolution](overload-resolution.md) for the complete ranking rules.

## Member and nested functions

Within a structure, `.` declares an instance member and `::` declares a nested
function that receives no object:

```quxlang
::counter STRUCT
{
  .value VAR I32;

  .read FUNCTION() CONST: I32
  {
    RETURN .value;
  }
  .set FUNCTION(@ARG I32) MUT
  {
    .value := ARG;
  }

  ::zero FUNCTION(): counter
  {
    RETURN counter();
  }
}
```

The suffix `MUT`, `CONST`, `WRITE`, or `TEMP` declares the receiver qualifier
and is equivalent to an explicit `@THIS <qualifier>& THISTYPE` parameter.
`THIS` names the current object; `.member` is shorthand for its member.
Receiver and field rules are detailed on [Structures](structs-and-members.md).

## Calls and function values

Named and positional call arguments are evaluated in source order before the
selected function body begins. Calls may target a function symbol, member,
procedure pointer, or callable function value. See [Call Arguments](call-arguments.md)
and [Procedure Pointers and Function Values](procedure-pointers-and-function-values.md).

## Initialization parameters

`NVALUE[T]` declares an initialization parameter whose argument identifies
uninitialized destination storage for `T`. Ordinary functions, lambdas, and
callable objects may declare these parameters. Forwarding an initialization
parameter passes the original destination storage through ordinary overload
resolution.

```quxlang
::construct_number FUNCTION(@INITVAL NVALUE[I32])
{
  INIT := 42;
}

::forward_number FUNCTION(@INITVAL NVALUE[I32])
{
  construct_number(@INITVAL INITVAL);
  RETURN;
}
```

`INIT` selects the constructor of the current function's named `@INITVAL`
parameter. Its accepted forms are:

```quxlang
INIT;
INIT := expression;
INIT FROM expression;
INIT FROM CHECKED expression;
INIT :(@argument expression);
INIT :[expression, expression];
```

`FROM` accepts the same conversion modes as `NEW`. Constructor selection and
argument adaptation follow ordinary construction rules. `INIT` does not return;
subsequent statements and exit cleanup execute normally. A `VOID` function may
fall through after successful initialization.

Every normal function exit requires every initialization parameter to contain a
completed object. Branches, loops, and lexical scopes preserve and validate this
state. Reading an uninitialized destination, initializing a completed destination,
forwarding a destination twice, or consuming a completed output before return is
ill-formed. Uninitialized destinations cannot escape through lambda captures or
stored aliases. `NVALUE[T]` is a parameter type. It cannot be a variable or field
type, a function return type, an array element, a pointer or reference target, or
a type admitted by typed storage.

Normal return transfers the completed output to the caller. Exceptional exit
destroys completed outputs and partially constructed subobjects through ordinary
cleanup. The caller treats an output as completed only after its call returns
normally. This rule applies through forwarding chains.
