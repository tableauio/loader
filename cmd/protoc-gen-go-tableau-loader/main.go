package main

import (
	"flag"
	"fmt"

	"github.com/tableauio/loader/cmd/protoc-gen-go-tableau-loader/helper"
	"github.com/tableauio/loader/internal/options"
	"google.golang.org/protobuf/compiler/protogen"
	"google.golang.org/protobuf/types/descriptorpb"
	"google.golang.org/protobuf/types/pluginpb"
)

const version = "0.12.0"

var pkg *string
var sortedMap *bool

func main() {
	showVersion := flag.Bool("version", false, "print the version and exit")
	flag.Parse()
	if *showVersion {
		fmt.Printf("protoc-gen-go-tableau-loader %v\n", version)
		return
	}

	var flags flag.FlagSet
	pkg = flags.String("pkg", "tableau", "tableau package name")
	sortedMap = flags.Bool("sortedmap", false, "use golang.org/x/exp/collection/sorted.Map instead of pkg/treemap for ordered maps and ordered indexes (experimental, requires Go 1.27)")

	protogen.Options{
		ParamFunc: flags.Set,
	}.Run(func(gen *protogen.Plugin) error {
		helper.UseSortedMap = *sortedMap
		gen.SupportedFeatures = uint64(pluginpb.CodeGeneratorResponse_FEATURE_PROTO3_OPTIONAL | pluginpb.CodeGeneratorResponse_FEATURE_SUPPORTS_EDITIONS)
		gen.SupportedEditionsMinimum = descriptorpb.Edition_EDITION_PROTO2
		gen.SupportedEditionsMaximum = descriptorpb.Edition_EDITION_2024
		for _, f := range gen.Files {
			if !options.NeedGenFile(f) {
				continue
			}

			generateMessager(gen, f)
		}
		generateEmbed(gen)
		return nil
	})
}
