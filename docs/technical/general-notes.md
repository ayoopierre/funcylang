# Intro
This document stores notes and explanations of general functional semantics that may exist in HIR representation.

## ADTs - algebraic data types and pack expressions
`pack` expression usually refers to construction of algebraic data type (ADT). ADTs are created as a composite data type. This composition is reprsented via two operations a `sum` and a `product` (sometimes named `and` and `or`). The `sum` represents a choice. For instance a `Shape` may either be a `Circle` or a `Square` - this is equivalent of a union. The `product` type combines two types together. For instance a `Point` would contain `x` coordinate as an integer and `y` coordinate as a integer.

For instance a list can be represented as a ADT:
```Haskell
data List a = Nil | Cons a (List a)
```

## Let expressions
Basically the let expression of form:
$$
\operatorname{let} f x=y\operatorname{in}z
$$
represents in natural language substitution of variable $x$ in expression $z$ for value $y$. For instance in Haskell:
```Haskell
some_expr x y = let r = 6, s = 2 in  r * x + s * y
```
Which is equivalent to:
```Haskell
some_expr x y = 6 * x + 2 * y
```

## Match expressions
In general purpose of match expression is to provide conditional execution based on pattern matching. In Haskell this can be represented as:
```Haskell
result x = case x of
    pattern1 -> expr1
    pattern2 -> expr2
    _ -> expr3
```
Basically we create a mapping between some pattern of provided object and what we should return. This however can be more complex when matching against ADTs where we can extract underlying values of an ADT depending on how they were constructed. From code-gen perspective this may be equivalent to switch case statement enumerated by patterns.