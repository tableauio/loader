package loader_test

import (
	"errors"
	"testing"

	"github.com/tableauio/loader/_lab/sortedmap/protoconf"
	"github.com/tableauio/loader/_lab/sortedmap/protoconf/loader"
	"github.com/tableauio/tableau/format"
	"github.com/tableauio/tableau/load"
)

func prepareHub(t *testing.T) *loader.Hub {
	t.Helper()
	h := loader.NewHub()
	err := h.Load("../../test/testdata/conf/", format.JSON,
		load.IgnoreUnknownFields(),
		load.WithMessagerOptions(map[string]*load.MessagerOptions{
			"ItemConf": {
				Path: "../../test/testdata/conf/ItemConf.json",
			},
		}),
	)
	if err != nil {
		t.Fatalf("failed to load hub: %v", err)
	}
	return h
}

func Test_ItemConf_OrderedMap(t *testing.T) {
	h := prepareHub(t)
	conf := h.GetItemConf()
	if conf == nil {
		t.Fatal("ItemConf is nil")
	}
	orderedMap := conf.GetOrderedMap()
	if orderedMap == nil || orderedMap.Len() == 0 {
		t.Fatal("ItemConf ordered map is empty")
	}

	prev := uint32(0)
	n := 0
	for key := range orderedMap.All() {
		if key < prev {
			t.Errorf("ItemConf ordered map keys not ascending: %d after %d", key, prev)
		}
		prev = key
		n++
	}
	if n != orderedMap.Len() {
		t.Errorf("All() yielded %d keys, Len()=%d", n, orderedMap.Len())
	}
}

func Test_ItemConf_ParamExtType(t *testing.T) {
	h := prepareHub(t)
	conf := h.GetItemConf()
	m := conf.FindParamExtTypeMap()
	if m == nil {
		t.Fatal("FindParamExtTypeMap: returned nil")
	}
	if m.Len() != 6 {
		t.Errorf("FindParamExtTypeMap: expected len=6, got %d", m.Len())
	}

	prevParam := int32(-1)
	var prevExtType protoconf.FruitType
	havePrev := false
	for key, values := range m.All() {
		if havePrev && (key.Param < prevParam ||
			key.Param == prevParam && key.ExtType < prevExtType) {
			t.Errorf("FindParamExtTypeMap: keys not lexicographically ascending: (%d, %v) after (%d, %v)",
				key.Param, key.ExtType, prevParam, prevExtType)
		}
		prevParam = key.Param
		prevExtType = key.ExtType
		havePrev = true
		if got := conf.FindParamExtType(key.Param, key.ExtType); len(got) != len(values) {
			t.Errorf("FindParamExtType(%d, %v): point-lookup (%d) disagrees with map iteration (%d)",
				key.Param, key.ExtType, len(got), len(values))
		}
	}

	items := conf.FindParamExtType(1, protoconf.FruitType_FRUIT_TYPE_APPLE)
	if len(items) != 1 {
		t.Fatalf("FindParamExtType(1, APPLE): expected 1 item, got %d", len(items))
	}
	if items[0].GetName() != "apple" {
		t.Errorf("FindParamExtType(1, APPLE): expected name=apple, got %s", items[0].GetName())
	}
	if items := conf.FindParamExtType(999, protoconf.FruitType_FRUIT_TYPE_APPLE); len(items) != 0 {
		t.Errorf("FindParamExtType(999, APPLE): expected 0 items, got %d", len(items))
	}
}

func Test_FruitConf_OrderedFruit(t *testing.T) {
	h := prepareHub(t)
	conf := h.GetFruitConf()
	m := conf.FindOrderedFruitMap()
	if m == nil {
		t.Fatal("FindOrderedFruitMap: returned nil")
	}
	if m.Len() != 6 {
		t.Errorf("FindOrderedFruitMap: expected len=6, got %d", m.Len())
	}
	prev := int32(-1)
	for key := range m.All() {
		if key < prev {
			t.Errorf("FindOrderedFruitMap: keys not ascending: %d after %d", key, prev)
		}
		prev = key
	}

	items := conf.FindOrderedFruit(10)
	if len(items) != 1 || items[0].GetId() != 1001 {
		t.Fatalf("FindOrderedFruit(10): got %+v", items)
	}
	orange := int32(protoconf.FruitType_FRUIT_TYPE_ORANGE)
	items = conf.FindOrderedFruit1(orange, 25)
	if len(items) != 1 || items[0].GetId() != 2002 {
		t.Fatalf("FindOrderedFruit1(orange, 25): got %+v", items)
	}

	fruit6 := h.GetFruit6Conf()
	fruit6Items := fruit6.FindOrderedFruit1(orange, 15)
	if len(fruit6Items) != 3 {
		t.Fatalf("Fruit6 FindOrderedFruit1(orange, 15): expected 3 items, got %d", len(fruit6Items))
	}
	for i, wantID := range []int32{2000, 2001, 2009} {
		if gotID := fruit6Items[i].GetId(); gotID != wantID {
			t.Errorf("Fruit6 FindOrderedFruit1(orange, 15)[%d]: expected id=%d, got %d", i, wantID, gotID)
		}
	}
}

func Test_ActivityConf_OrderedMap(t *testing.T) {
	h := prepareHub(t)
	conf := h.GetActivityConf()
	if conf == nil {
		t.Fatal("ActivityConf is nil")
	}
	orderedMap := conf.GetOrderedMap()
	if orderedMap == nil || orderedMap.Len() == 0 {
		t.Fatal("ActivityConf ordered map is empty")
	}

	prev := uint64(0)
	var activityID uint64
	var chapterID uint32
	var sectionID uint32
	for key, val := range orderedMap.All() {
		if key < prev {
			t.Errorf("ordered map keys not ascending: %d after %d", key, prev)
		}
		prev = key
		if val == nil || val.First == nil {
			t.Fatalf("activity %d: nested ordered map is nil", key)
		}
		for chapterKey, chapter := range val.First.All() {
			if chapter == nil || chapter.Second == nil {
				t.Fatalf("activity %d: chapter value is nil", key)
			}
			activityID = key
			chapterID = chapterKey
			for sectionKey := range chapter.First.All() {
				sectionID = sectionKey
				break
			}
			break
		}
		if activityID != 0 {
			break
		}
	}

	if activityID == 0 || chapterID == 0 || sectionID == 0 {
		t.Fatal("failed to find nested ordered-map fixture keys")
	}
	if _, err := conf.GetOrderedMap1(activityID); err != nil {
		t.Fatalf("GetOrderedMap1(%d): %v", activityID, err)
	}
	if _, err := conf.GetOrderedMap2(activityID, chapterID); err != nil {
		t.Fatalf("GetOrderedMap2(%d, %d): %v", activityID, chapterID, err)
	}
	if _, err := conf.GetOrderedMap3(activityID, chapterID, sectionID); err != nil {
		t.Fatalf("GetOrderedMap3(%d, %d, %d): %v", activityID, chapterID, sectionID, err)
	}
	if _, err := conf.GetOrderedMap1(0); !errors.Is(err, loader.ErrNotFound) {
		t.Fatalf("GetOrderedMap1(0): expected ErrNotFound, got %v", err)
	}
	if _, err := conf.GetOrderedMap2(activityID, 0); !errors.Is(err, loader.ErrNotFound) {
		t.Fatalf("GetOrderedMap2(%d, 0): expected ErrNotFound, got %v", activityID, err)
	}
	if _, err := conf.GetOrderedMap3(activityID, chapterID, 0); !errors.Is(err, loader.ErrNotFound) {
		t.Fatalf("GetOrderedMap3(%d, %d, 0): expected ErrNotFound, got %v", activityID, chapterID, err)
	}
}
