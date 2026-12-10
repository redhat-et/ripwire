// forcallerhopfix/rankgo — UPWARD-2HOP F2: the seed method (memStore.Put) is reached through an interface, so its only first-hop caller is a by-name match
// Store embeds fmt.Stringer (outside the tree): its method set is OPEN, so s.Put stays a by-name match. Its closed twin
// (built by test/forcallerhopcheck.sh with the embed removed) proves s.Put as a dispatch edge (GO-DISPATCH).
package store

import (
	"errors"
	"fmt"
)

type Store interface {
	Put(key string) error
	fmt.Stringer
}

type memStore struct{ keys []string }

func (m *memStore) Put(key string) error {
	for _, k := range m.keys {
		if k == key {
			return errors.New("duplicate key error")
		}
	}
	m.keys = append(m.keys, key)
	return nil
}

type diskStore struct{}

func (d *diskStore) Put(key string) error { return nil }

func (m *memStore) String() string  { return "mem" }
func (d *diskStore) String() string { return "disk" }

func saveAll(s Store, keys []string) (err error) {
	for i := 0; i < len(keys) && err == nil; i++ {
		err = s.Put(keys[i])
	}
	return err
}

func Import(keys []string) error {
	return saveAll(&memStore{}, keys)
}

func Sync(keys []string) error {
	return saveAll(&diskStore{}, keys)
}
