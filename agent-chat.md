# Yêu cầu triển khai kế hoạch đã duyệt

```text
Hãy triển khai kế hoạch <ID> trong checkout quản lý <đường dẫn đã duyệt>.
Chỉ làm trong worktree và phạm vi đã được phép. Đọc kế hoạch hiện tại và
checkpoint đang có. Chạy các phép kiểm áp dụng rồi ghi tiến độ, kết quả,
bằng chứng và điểm chặn còn lại.
```

Xem [quy trình phát triển](vi/docs/development-management.md) để chỉ định phạm vi
và báo cáo kết quả.

## Prompt tiếp tục tác vụ khi hết quota hoặc đổi tài khoản

```text
Hãy tiếp tục tác vụ còn dang dở

Continue the task that is still in progress
```

```text
Hãy tiếp tục tác vụ đang dang dở bằng CIRNET Task Continuity. Dùng `scripts/task-continuity.ps1 bootstrap` từ checkout `cirnet-testing` đã duyệt theo `en/docs/distribution.md`. Xác minh checkpoint, đối chiếu Git và quyền hiện hành. Giữ thay đổi có sẵn và lưu checkpoint mới ở mốc tiếp theo.
```
