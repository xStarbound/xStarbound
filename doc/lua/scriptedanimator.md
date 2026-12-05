# `animationConfig`

The `animationConfig` table contains functions for getting configuration options from the base entity and its networked animator.

It is available only in client side rendering scripts.

---

#### `Json` animationConfig.animationParameter(`String` key)

Returns a networked value set by the parent entity's master script.

---

#### `String` animationConfig.animationState(`String` stateType)

> **Only available on xStarbound v5.0+ and OpenStarbound.**

Returns the current state name for the specified animation state type.

---

#### `bool` animationConfig.hasTransformationGroup(`String` transformationGroup)

> **Only available on xStarbound v5.0+ and OpenStarbound.**

Returns whether the animator contains the specified transformation group.

---

#### `bool` animationConfig.flipped()

> **Only available on xStarbound v5.0+ and OpenStarbound.**

Returns whether the animator is currently flipped horizontally.

---

#### `float` animationConfig.flippedRelativeCenterLine()

> **Only available on xStarbound v5.0+ and OpenStarbound.**

Returns the animator's horizontal flip center line offset.

---

#### `Vec2F` animationConfig.partPoint(`String` partName, `String` propertyName)

Returns a `Vec2F` configured in a part's properties with all of the part's transformations applied to it.

---

#### `PolyF` animationConfig.partPoly(`String` partName, `String` propertyName)

Returns a `PolyF` configured in a part's properties with all the part's transformations applied to it.

---

#### `Vec2F` animationConfig.transformPoint(`Vec2F` point, `String` partName)

> **Only available on xStarbound and OpenStarbound.**

Applies the specified part's transformation to the given point.

---

#### `PolyF` animationConfig.transformPoly(`PolyF` poly, `String` partName)

> **Only available on xStarbound and OpenStarbound.**

Applies the specified part's transformation to the given polygon.
