# Nền tảng quản lý phát triển

[Kho Context đã chuẩn bị](../../management/context/project-state.md) là bản chiếu cục bộ của mốc Context đã commit. Kho phục vụ review và tra cứu chỉ đọc. Các client Chat và Agent tiếp tục dùng nguồn Context đã cấu hình. DEC-001, DEC-003 và DEC-008 vẫn có hiệu lực cho đến khi chủ dự án thay đổi rõ ràng. [Nguồn thẩm quyền](https://github.com/cirnetlab/cirnet-context/blob/bbe97ecb7cd8ffd0bc24dd3128b3b34bebb862bf/AGENTS.md)

| Ranh giới | Chủ quản và lưu trữ |
| --- | --- |
| Lập kế hoạch và đặc tả | [State](../../management/context/project-state.md), [Roadmap](../../management/context/roadmap.md) và hồ sơ nhiệm vụ đã duyệt chứa kế hoạch, phạm vi, phụ thuộc và tiêu chí nghiệm thu. Các đặc tả kỹ thuật giữ chủ quản hiện hành. |
| Nhiệm vụ, quyết định và vấn đề | `management/context/tasks/`, `decisions/` và `known-issues/` chứa hồ sơ có thể chỉnh sửa khi chính thức áp dụng. ID giữ nguyên. Nhiệm vụ đã kết thúc và hồ sơ đã giải quyết hoặc bị thay thế nằm trong kho lịch sử đã niêm phong. |
| Thực thi và tiến độ Agent | [Task Continuity](task-continuity.md) quản lý checkpoint, tiếp tục và bàn giao. Tiến độ, phê duyệt phạm vi, nghiệm thu và phát hành là các sự kiện riêng. |
| Kiểm chứng, bằng chứng và adapter | Các engine kiểm chứng, benchmark, kiểm soát tiến trình, đóng gói và cài đặt giữ điểm vào và trách nhiệm quản lý bằng chứng. Adapter sau này gọi các điểm vào đó. |
| Lịch sử | Có thể đọc [Changelog](../../management/context/archive/changelog.md), chỉ mục theo ngày, liên kết bằng chứng gốc và hồ sơ đã lưu. [Manifest nhập liệu](../../management/context/migration-manifest.json) gắn mỗi tệp với nguồn và ghi nhận gói Git phục hồi đã đối chiếu từng byte. [Giấy phép Context](../../management/context/LICENSE) |

Tệp trong Git là nguồn chuẩn của kế hoạch và dữ liệu nhiệm vụ. Lõi Rust sau này có thể đọc tệp cục bộ. SQLite có thể lưu chỉ mục tái tạo được hoặc trạng thái vận hành. Giao diện Qt sau này có thể tái sử dụng điều hướng, cửa sổ chính, chủ đề, cách trình bày cài đặt và widget dùng chung từ [mẫu giao diện lịch sử](https://github.com/cirnetlab/cirnet-rules/tree/52c163e638578bc8f8afe03b3d7bf7e2c0d21b8c/desktop).

## Đọc và kiểm tra

Chạy từ checkout Rules với Python 3.10 trở lên và thư viện chuẩn.

```powershell
python -I -B management/records.py get NV-004
python -I -B management/records.py get DEC-008
python -I -B management/records.py history 2026-12-07
python -I -B management/records.py validate
python -I -B management/records.py validate --verify-import
```

Mỗi ID phân giải đến đúng một hồ sơ. Lệnh kiểm tra đối chiếu vị trí theo vòng đời, liên kết cục bộ và mã băm kho lịch sử. Tùy chọn kiểm tra nhập liệu đối chiếu thêm mã băm ban đầu của hồ sơ đang hoạt động. Các phép kiểm chạy trên cây tệp cục bộ. Context CLI gốc kiểm tra snapshot đã commit của chính nó.

## Ranh giới Task Engine

[PoC Rust](../../management/task-engine-poc/Cargo.toml) đánh giá các nhiệm vụ giả lập đi kèm. Context lưu trong Git đã được chuẩn bị làm đầu vào khi áp dụng chính thức. Công cụ Python hiện có tiếp tục cung cấp tra cứu chỉ đọc cho hồ sơ chuẩn và kho lưu trữ đã niêm phong. [Nguồn upstream và thông báo giấy phép](../../management/task-engine-poc/PROVENANCE.md)

| Ranh giới | Hợp đồng |
| --- | --- |
| Hồ sơ đã duyệt | Mỗi ID CIRNET ổn định phân giải đến đúng một hồ sơ Markdown trong kho đang hoạt động và kho lịch sử. Hồ sơ giữ liên kết repository, milestone, phạm vi, vòng đời, phụ thuộc, tiêu chí nghiệm thu và tham chiếu bằng chứng. Hồ sơ lịch sử giữ danh tính và nguồn gốc chỉ đọc. |
| Thực thi và nghiệm thu | Task Continuity quản lý tiến độ thực thi. Kiểm thử và claim cung cấp bằng chứng kiểm chứng. Chủ dự án phê duyệt phạm vi và nghiệm thu rõ ràng. Điều kiện phụ thuộc chỉ được thỏa khi kết quả hoàn thành đã được nghiệm thu tường minh và gắn với bằng chứng đã xác minh. Nhiệm vụ bị hủy vẫn tra cứu được theo ID lịch sử và không đáp ứng điều kiện phụ thuộc. |
| Trạng thái sẵn sàng | Đánh giá toàn bộ tập hồ sơ được phép đọc trước khi lọc để hiển thị. Nhiệm vụ đang hoạt động đã được duyệt chỉ sẵn sàng khi mọi công việc tiên quyết đã nghiệm thu. Từ chối ID trùng, metadata sai, phụ thuộc thiếu, tự phụ thuộc và chu trình trước khi trả về bất kỳ kết quả có thể thực thi nào. |
| Kết quả cho bên sử dụng | PoC xuất JSON có phiên bản schema, thứ tự theo ID, vòng đời, liên kết, tham chiếu nghiệm thu, trạng thái sẵn sàng và các ID đang chặn. CLI, MCP và Qt có thể dùng ranh giới Rust chỉ đọc sau này. Adapter production phải xác minh mã băm snapshot và kho lịch sử, quyền đọc, tính toàn vẹn tham chiếu và thẩm quyền nghiệm thu trước khi tạo đầu vào. |

PoC đọc metadata giả lập theo bố cục Context. Tham chiếu bằng chứng giả lập minh họa cú pháp và điều kiện nghiệm thu. Chạy hai ca đi kèm từ Rules với thư mục đích Cargo bên ngoài kho. Ràng buộc token và fixture trong PoC chỉ áp dụng cho thử nghiệm này.

```powershell
cargo run --offline --locked --manifest-path management/task-engine-poc/Cargo.toml -- before
cargo run --offline --locked --manifest-path management/task-engine-poc/Cargo.toml -- after
```

## Lộ trình

1. Nền tảng sạch và lưu trữ Context.
2. Lập kế hoạch và quản lý nhiệm vụ.
3. Thực thi và theo dõi tiến độ Agent.
4. Kiểm thử, benchmark và bằng chứng.
5. Qt Dashboard.
6. Thí điểm và chuyển đổi cuối.

<!-- source: en/docs/development-management.md -->
<!-- source-sha256: 93ef8934ca177172861c61e776c849de887b6b8c6a3ffc25520f3af1469219d5 -->
