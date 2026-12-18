// p27-go_workers のスターター（make validate で、テストが失敗することを確かめる）。
package workers

import (
	"context"
	"errors"
)

var ErrBadLimit = errors.New("workers: limit must be at least 1")

type Result[R any] struct {
	Index int
	Value R
	Err   error
}

func Map[T, R any](ctx context.Context, inputs []T, limit int, fn func(context.Context, T) (R, error)) ([]R, error) {
	return nil, errors.New("not implemented")
}

func Stream[T, R any](ctx context.Context, in <-chan T, limit int, fn func(context.Context, T) (R, error)) (<-chan Result[R], error) {
	return nil, errors.New("not implemented")
}
