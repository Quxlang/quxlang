// Command unicode_tables generates immutable Quxlang tables from a pinned
// Unicode Character Database archive. It requires no network access.
package main

import (
	"archive/zip"
	"bufio"
	"bytes"
	"crypto/sha256"
	"fmt"
	"io"
	"log"
	"os"
	"slices"
	"strconv"
	"strings"
)

const version = "18.0.0"
const archiveDigest = "7b3e555514060b92290d154f53655c5eb0fa62b16eb04c03434ff72d1a66a0d8"
const pageSize = 128
const codePointCount = 0x110000

var categories = strings.Fields("Cn Lu Ll Lt Lm Lo Mn Mc Me Nd Nl No Pc Pd Ps Pe Pi Pf Po Sm Sc Sk So Zs Zl Zp Cc Cf Cs Co")
var graphemeBreaks = strings.Fields("Other CR LF Control Extend ZWJ Regional_Indicator Prepend SpacingMark L V T LV LVT")
var indicBreaks = strings.Fields("None Consonant Extend Linker")
var eastAsianWidths = strings.Fields("N Na H A W F")

// Attribute offsets also determine the generated mask constants.
var flags = map[string]uint{
	"White_Space":                  19,
	"Alphabetic":                   20,
	"Uppercase":                    21,
	"Lowercase":                    22,
	"Case_Ignorable":               23,
	"Cased":                        24,
	"XID_Start":                    25,
	"XID_Continue":                 26,
	"Extended_Pictographic":        27,
	"Emoji_Presentation":           28,
	"Default_Ignorable_Code_Point": 29,
	"Emoji":                        37,
	"Composition_Trailing":         38,
}

type mapping map[int][]int
type database struct {
	properties                     [codePointCount]uint64
	canonical, compatibility       mapping
	lower, upper, fold             mapping
	fullLower, fullUpper, fullFold mapping
	excluded                       map[int]bool
	compositions                   map[uint64]int
}

func check(err error) {
	if err != nil {
		log.Fatal(err)
	}
}

func number(text string, base int) int {
	n, err := strconv.ParseUint(text, base, 32)
	check(err)
	return int(n)
}

func index(names []string, name string) uint64 {
	found := slices.Index(names, name)
	if found < 0 {
		log.Fatalf("Unknown Unicode property %q", name)
	}
	return uint64(found)
}

func codePoints(text string) []int {
	var result []int
	for _, part := range strings.Fields(text) {
		result = append(result, number(part, 16))
	}
	return result
}

func readRecords(files *zip.Reader, path string, consume func([]string)) {
	input, err := files.Open(path)
	check(err)
	reader := bufio.NewScanner(input)
	for reader.Scan() {
		line, _, _ := strings.Cut(reader.Text(), "#")
		if strings.TrimSpace(line) == "" {
			continue
		}
		parts := strings.Split(line, ";")
		for column := range parts {
			parts[column] = strings.TrimSpace(parts[column])
		}
		consume(parts)
	}
	check(reader.Err())
	check(input.Close())
}

func readProperties(files *zip.Reader, path string, consume func(int, []string)) {
	readRecords(files, path, func(fields []string) {
		left, right, span := strings.Cut(fields[0], "..")
		first := number(left, 16)
		last := first
		if span {
			last = number(right, 16)
		}
		for point := first; point <= last; point++ {
			consume(point, fields[1:])
		}
	})
}

func (data *database) readCharacters(files *zip.Reader) {
	var start int
	readRecords(files, "UnicodeData.txt", func(fields []string) {
		point := number(fields[0], 16)
		if strings.HasSuffix(fields[1], ", First>") {
			start = point
			return
		}
		property := index(categories, fields[2]) | uint64(number(fields[3], 10))<<5
		if fields[6] != "" {
			property |= uint64(number(fields[6], 10)) << 33
		}
		if strings.HasSuffix(fields[1], ", Last>") {
			for current := start; current < point; current++ {
				data.properties[current] = property
			}
		}
		data.properties[point] = property
		if fields[5] != "" {
			if _, sequence, tagged := strings.Cut(fields[5], ">"); tagged {
				data.compatibility[point] = codePoints(sequence)
			} else {
				data.canonical[point] = codePoints(fields[5])
			}
		}
		if fields[12] != "" {
			data.upper[point] = codePoints(fields[12])
		}
		if fields[13] != "" {
			data.lower[point] = codePoints(fields[13])
		}
	})
}

// Locale-sensitive mappings have explicit conditions. The language-neutral
// final sigma rule is evaluated in the caller's text context.
func (data *database) readCaseMappings(files *zip.Reader) {
	readRecords(files, "SpecialCasing.txt", func(fields []string) {
		if fields[4] == "" {
			point := number(fields[0], 16)
			data.fullLower[point] = codePoints(fields[1])
			data.fullUpper[point] = codePoints(fields[3])
		}
	})
	readRecords(files, "CaseFolding.txt", func(fields []string) {
		point := number(fields[0], 16)
		switch fields[1] {
		case "C", "S":
			data.fold[point] = codePoints(fields[2])
		case "F":
			data.fullFold[point] = codePoints(fields[2])
		}
	})
}

func (data *database) readAttributes(files *zip.Reader) {
	for _, path := range []string{"PropList.txt", "DerivedCoreProperties.txt", "emoji/emoji-data.txt"} {
		readProperties(files, path, func(point int, fields []string) {
			if shift, found := flags[fields[0]]; found {
				data.properties[point] |= 1 << shift
			} else if fields[0] == "InCB" {
				data.properties[point] |= index(indicBreaks, fields[1]) << 17
			}
		})
	}
	readProperties(files, "auxiliary/GraphemeBreakProperty.txt", func(point int, fields []string) {
		data.properties[point] |= index(graphemeBreaks, fields[0]) << 13
	})
	readProperties(files, "EastAsianWidth.txt", func(point int, fields []string) {
		data.properties[point] |= index(eastAsianWidths, fields[0]) << 30
	})
	readProperties(files, "DerivedNormalizationProps.txt", func(point int, fields []string) {
		if fields[0] == "Full_Composition_Exclusion" {
			data.excluded[point] = true
		}
	})
	for point, pair := range data.canonical {
		if !data.excluded[point] && len(pair) == 2 {
			key := uint64(pair[0])<<21 | uint64(pair[1])
			data.compositions[key] = point
			data.properties[pair[1]] |= 1 << flags["Composition_Trailing"]
		}
	}
}

// Expand recursively at generation time. The runtime performs canonical
// ordering across the boundaries between successive expanded mappings.
func (data *database) expand(point int, compatibility bool) []int {
	sequence := data.canonical[point]
	if compatibility && sequence == nil {
		sequence = data.compatibility[point]
	}
	if sequence == nil {
		return []int{point}
	}
	var result []int
	for _, part := range sequence {
		result = append(result, data.expand(part, compatibility)...)
	}
	return result
}

func (data *database) decompositions() (mapping, mapping) {
	canonical := mapping{}
	compatibility := mapping{}
	for point := range data.canonical {
		canonical[point] = data.expand(point, false)
		full := data.expand(point, true)
		if !slices.Equal(canonical[point], full) {
			compatibility[point] = full
		}
	}
	for point := range data.compatibility {
		compatibility[point] = data.expand(point, true)
	}
	return canonical, compatibility
}

// Each printable character carries six bits. Fixed-width records can be
// indexed directly from Quxlang string constants on either byte order.
func packed(value uint64, digits int) string {
	result := make([]byte, digits)
	for position := digits - 1; position >= 0; position-- {
		result[position] = byte(value&63) + 48
		value >>= 6
	}
	if value != 0 {
		log.Fatal("Unicode table field exceeds its allotted width")
	}
	return string(result)
}

func table(output io.Writer, name string, records []string) {
	count := (len(records) + pageSize - 1) / pageSize
	fmt.Fprintf(output, "\n  ::%s_count STATIC SZ := %d;\n", name, len(records))
	fmt.Fprintf(output, "  ::%s STATIC [%d]STRING_CONSTANT := [%d]STRING_CONSTANT(%% [\n", name, count, count)
	for page := 0; page < count; page++ {
		first := page * pageSize
		last := min(first+pageSize, len(records))
		if page != 0 {
			fmt.Fprintln(output, ",")
		}
		fmt.Fprintf(output, "    %q", strings.Join(records[first:last], ""))
	}
	fmt.Fprintln(output, "\n  ]);")
}

// Equal attributes share a number. Equal pages of those numbers share a
// block, including the long runs of unassigned and private-use code points.
func (data *database) writeProperties(output io.Writer) {
	properties := map[uint64]int{}
	pages := map[[pageSize]int]int{}
	var numbers, blocks, attributes []string
	for start := 0; start < codePointCount; start += pageSize {
		var page [pageSize]int
		for position := range page {
			property := data.properties[start+position]
			identifier, found := properties[property]
			if !found {
				identifier = len(properties)
				properties[property] = identifier
				attributes = append(attributes, packed(property, 7))
			}
			page[position] = identifier
		}
		block, found := pages[page]
		if !found {
			block = len(pages)
			pages[page] = block
			for _, value := range page {
				blocks = append(blocks, packed(uint64(value), 2))
			}
		}
		numbers = append(numbers, packed(uint64(block), 2))
	}
	table(output, "page_numbers", numbers)
	table(output, "property_blocks", blocks)
	table(output, "attributes", attributes)
}

func sortedKeys[K ~int | ~uint64 | ~string, V any](items map[K]V) []K {
	result := make([]K, 0, len(items))
	for key := range items {
		result = append(result, key)
	}
	slices.Sort(result)
	return result
}

// Single-scalar results fit in a record. The high bit tags a sequence
// reference. Its low five bits give the length and the rest give the offset.
type sequences struct {
	references map[string]uint64
	values     []string
}

func (pool *sequences) intern(sequence []int) uint64 {
	if len(sequence) == 1 {
		return uint64(sequence[0])
	}
	if len(sequence) == 0 || len(sequence) >= 32 || len(pool.values) >= 1<<18 {
		log.Fatal("Unicode sequence outside representable range")
	}
	var data []string
	for _, value := range sequence {
		data = append(data, packed(uint64(value), 4))
	}
	key := strings.Join(data, "")
	if reference, found := pool.references[key]; found {
		return reference
	}
	reference := 1<<23 | uint64(len(pool.values))<<5 | uint64(len(sequence))
	pool.references[key] = reference
	pool.values = append(pool.values, data...)
	return reference
}

func (pool *sequences) writeMapping(output io.Writer, name string, entries mapping) {
	var records []string
	for _, key := range sortedKeys(entries) {
		reference := pool.intern(entries[key])
		records = append(records, packed(uint64(key), 4)+packed(reference, 4))
	}
	table(output, name, records)
}

func (data *database) writeTables(output io.Writer) {
	fmt.Fprintln(output, "LANGUAGE QUXLANG EN 0.0;")
	fmt.Fprintln(output, "\n// Generated by misc/unicode_tables from the Unicode Character Database.")
	fmt.Fprintln(output, "// Copyright © 1991-2026 Unicode, Inc. Distributed under the Unicode License v3 in LICENSE.txt.")
	fmt.Fprintf(output, "::version STATIC STRING_CONSTANT := %q;\n", version)
	fmt.Fprintln(output, "\nPRIVATE(MODULE) ::tables NAMESPACE\n{")
	for _, name := range sortedKeys(flags) {
		fmt.Fprintf(output, "  ::%s_mask STATIC U64 := %d;\n", strings.ToLower(name), uint64(1)<<flags[name])
	}
	data.writeProperties(output)
	canonical, compatibility := data.decompositions()
	pool := sequences{references: map[string]uint64{}}
	pool.writeMapping(output, "canonical", canonical)
	pool.writeMapping(output, "compatibility", compatibility)
	pool.writeMapping(output, "lower", data.lower)
	pool.writeMapping(output, "upper", data.upper)
	pool.writeMapping(output, "fold", data.fold)
	pool.writeMapping(output, "full_lower", data.fullLower)
	pool.writeMapping(output, "full_upper", data.fullUpper)
	pool.writeMapping(output, "full_fold", data.fullFold)
	table(output, "expansions", pool.values)
	var pairs []string
	for _, key := range sortedKeys(data.compositions) {
		pairs = append(pairs, packed(key, 7)+packed(uint64(data.compositions[key]), 4))
	}
	table(output, "pairs", pairs)
	fmt.Fprintln(output, "}")
}

func main() {
	if len(os.Args) != 3 {
		log.Fatal("Usage: unicode_tables UCD.zip tables.qxs")
	}
	archive, err := os.ReadFile(os.Args[1])
	check(err)
	if fmt.Sprintf("%x", sha256.Sum256(archive)) != archiveDigest {
		log.Fatalf("Expected the Unicode %s archive with SHA-256 %s", version, archiveDigest)
	}
	files, err := zip.NewReader(bytes.NewReader(archive), int64(len(archive)))
	check(err)
	data := &database{
		canonical: mapping{}, compatibility: mapping{},
		lower: mapping{}, upper: mapping{}, fold: mapping{},
		fullLower: mapping{}, fullUpper: mapping{}, fullFold: mapping{},
		excluded: map[int]bool{}, compositions: map[uint64]int{},
	}
	data.readCharacters(files)
	data.readAttributes(files)
	data.readCaseMappings(files)
	var output bytes.Buffer
	data.writeTables(&output)
	check(os.WriteFile(os.Args[2], output.Bytes(), 0644))
}
