package helper

import (
	"fmt"

	"google.golang.org/protobuf/compiler/protogen"
)

// UseSortedMap switches ordered-map and ordered-index containers from
// pkg/treemap to golang.org/x/exp/collection/sorted.Map.
// Set from the plugin parameter "sortedmap" before generation.
var UseSortedMap bool

// OrderedMapType is the container type name (treemap.TreeMap or sorted.Map).
func OrderedMapType(g *protogen.GeneratedFile) string {
	if UseSortedMap {
		return g.QualifiedGoIdent(SortedMapPackage.Ident("Map"))
	}
	return g.QualifiedGoIdent(TreeMapPackage.Ident("TreeMap"))
}

// OrderedMapNew returns a constructor call.
// ctor is the treemap constructor ("New" or "New2").
// compareExpr is the sorted.Map comparison: empty means cmp.Compare,
// otherwise a generated func(K, K) int name. Ignored unless UseSortedMap.
func OrderedMapNew(g *protogen.GeneratedFile, ctor, keyType, valueType, compareExpr string) string {
	if UseSortedMap {
		if compareExpr == "" {
			compareExpr = g.QualifiedGoIdent(CmpPackage.Ident("Compare"))
		}
		return fmt.Sprintf("%s[%s, %s](%s)", g.QualifiedGoIdent(SortedMapPackage.Ident("NewMap")), keyType, valueType, compareExpr)
	}
	return fmt.Sprintf("%s[%s, %s]()", g.QualifiedGoIdent(TreeMapPackage.Ident(ctor)), keyType, valueType)
}

// CmpCompare is the qualified cmp.Compare identifier.
func CmpCompare(g *protogen.GeneratedFile) string {
	return g.QualifiedGoIdent(CmpPackage.Ident("Compare"))
}

// MapPutMethod is TreeMap.Put or sorted.Map.Set.
func MapPutMethod() string {
	if UseSortedMap {
		return "Set"
	}
	return "Put"
}

// MapGetMethod is TreeMap.Get or sorted.Map.Lookup.
// Both return (value, found).
func MapGetMethod() string {
	if UseSortedMap {
		return "Lookup"
	}
	return "Get"
}

// OrderedContainerWord is the noun used in generated comments.
func OrderedContainerWord() string {
	if UseSortedMap {
		return "sorted map"
	}
	return "treemap"
}
