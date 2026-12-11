# Quản lý phát triển

## Quy trình cho chủ dự án và coding agent

1. Trao đổi lộ trình, milestone và kế hoạch với AI Chat. Trong **Lộ trình &
   Kế hoạch**, chủ dự án lưu phạm vi, yêu cầu và tiêu chí nghiệm thu đã duyệt.
   Chỉ tách thêm nhiệm vụ khi việc chia nhỏ giúp triển khai.
2. Mở coding agent trực tiếp trong worktree được phép và cung cấp checkout
   quản lý cùng ID kế hoạch đã duyệt. Agent đọc kế hoạch và các tham chiếu
   áp dụng, kiểm tra phạm vi và checkpoint rồi triển khai và kiểm chứng.
3. Agent ghi thay đổi triển khai, kết quả, bằng chứng và điểm chặn theo bản
   kế hoạch đã chọn. Mở lại Dashboard hoặc làm mới **Tiến độ & Changelog**
   để xem các mục theo ngày.
4. Chủ dự án rà soát kết quả và ghi nhận nghiệm thu theo quy trình phê duyệt
   áp dụng. Dùng **Kiểm thử** và **Benchmark** cho các phép kiểm độc lập.

Ví dụ, yêu cầu coding agent “Triển khai kế hoạch plan-1 đã duyệt từ checkout
quản lý này trong worktree được phép. Đọc kế hoạch và checkpoint hiện tại,
sau đó ghi thay đổi và kết quả kiểm chứng thực tế.”

CLI dùng chung `scripts/development-plan.ps1` đọc và ghi
`management/development-plans.json` trong worktree Git đã chọn. Liệt kê
các hồ sơ và nạp kế hoạch đã duyệt khi Dashboard đóng.

```powershell
./scripts/development-plan.ps1 -Action List -Repository $management
'{"id":"plan-1"}' |
    pwsh -NoProfile -NonInteractive -File scripts/development-plan.ps1 -Action Context -Repository $management
```

Chủ dự án dùng `Save` để tạo hoặc sửa lộ trình, milestone và kế hoạch.
Khi ghi, gửi `result.basis` hiện tại, hồ sơ dự kiến và
`-ConfirmOwner` hoặc `confirmOwner: true`. Dùng `RecordProgress` để ghi thay đổi thực tế
với ID kế hoạch, basis và mục tiến độ. Có thể truyền JSON qua `-RequestFile`.
Nếu xung đột, tải lại và rà soát phần việc bị ảnh hưởng trước khi ghi lại.
Sửa đổi quan trọng giữ bản và kết quả đã ghi, đồng thời đánh giá lại mức áp
dụng. Dùng [Task Continuity](distribution.md#task-continuity) cho checkpoint
và công việc bị gián đoạn. Duyệt kế hoạch xác định phạm vi. Thay đổi yêu cầu,
nghiệm thu độc lập và công bố cần quyền riêng.

Để diễn tập, truyền `-Isolated` với worktree Git dùng riêng, có commit cục bộ
và không có origin. Tùy chọn khởi chạy Dashboard `--isolated-authoring` bật
phạm vi tương ứng. Giữ hồ sơ Context đã nhập ở trạng thái chuẩn bị và theo dõi
[các cổng quản trị](#pilot-phase-7-và-các-cổng-quản-trị).

## Kiểm thử và benchmark độc lập

Mở **Kiểm thử** hoặc **Benchmark**, chọn worktree cục bộ và commit chính xác,
rồi xem trước phép kiểm được hỗ trợ. Kiểm tra tệp thực thi, đầu vào và điều
kiện cần có trước khi cho phép chạy. Mở kết quả để xem chẩn đoán và bằng chứng.
Lịch sử, so sánh và xuất kết quả dùng chung engine với CLI.

Dùng đường dẫn tuyệt đối tới `rustc` native đã duyệt. Khi dùng Rustup,
lấy đường dẫn bằng `rustup which rustc`. Ví dụ sau xem trước và chạy kiểm
thử phần mềm sau khi chủ dự án duyệt bản xem trước.

```powershell
$target = @('-Repository', $checkout, '-Revision', $commit, '-Engine', $rustc)
./scripts/run-verification.ps1 -Action Discover -Repository $checkout -Revision $commit -Engine $rustc
$preview = '{"checkId":"rust-test"}' |
    pwsh -NoProfile -NonInteractive -File scripts/run-verification.ps1 -Action Preview @target |
    ConvertFrom-Json
# Review the preview before supplying authorization.
$run = @{
    checkId = 'rust-test'
    fingerprint = $preview.result.fingerprint
    authorized = $true
    runId = [guid]::NewGuid().ToString('N')
}
$run | ConvertTo-Json -Compress |
    pwsh -NoProfile -NonInteractive -File scripts/run-verification.ps1 -Action Run @target
```

Chọn `rust-benchmark` để đo phần mềm. Engine chạy khởi động một lần và đo
năm lần. `History` liệt kê các lượt chạy. `Status`, `Cancel` và `Export`
nhận `runId`. `Compare` nhận `runId` ứng với candidate và
`baselineRunId`, rồi kiểm tra khả năng so sánh giữa hai phép đo. Dùng [CLI
chất lượng hiện có](#quản-lý-chất-lượng-hợp-nhất) để xem danh mục adapter rộng
hơn, phân tích ảnh hưởng, tái sử dụng bằng chứng và dùng fixture tích hợp.
[Benchmark Agent](behavioral-evaluation.md) là tùy chọn với quyền riêng.

## Context đã chuẩn bị và các giao diện kỹ thuật được duy trì

[Kho Context đã chuẩn bị](../../management/context/project-state.md) là bản chiếu cục bộ của mốc Context đã commit. Kho phục vụ review và tra cứu chỉ đọc. Các client Chat và Agent tiếp tục dùng nguồn Context đã cấu hình. DEC-001, DEC-003 và DEC-008 vẫn có hiệu lực cho đến khi chủ dự án thay đổi rõ ràng. [Nguồn thẩm quyền](https://github.com/cirnetlab/cirnet-context/blob/bbe97ecb7cd8ffd0bc24dd3128b3b34bebb862bf/AGENTS.md)

| Ranh giới | Chủ quản và lưu trữ |
| --- | --- |
| Lập kế hoạch và đặc tả | [State](../../management/context/project-state.md), [Roadmap](../../management/context/roadmap.md) và hồ sơ nhiệm vụ đã duyệt chứa kế hoạch, phạm vi, phụ thuộc và tiêu chí nghiệm thu. Các đặc tả kỹ thuật giữ chủ quản hiện hành. |
| Nhiệm vụ, quyết định và vấn đề | `management/context/tasks/`, `decisions/` và `known-issues/` chứa hồ sơ có thể chỉnh sửa khi chính thức áp dụng. ID giữ nguyên. Nhiệm vụ đã kết thúc và hồ sơ đã giải quyết hoặc bị thay thế nằm trong kho lịch sử đã niêm phong. |
| Thực thi và tiến độ Agent | [Task Continuity](task-continuity.md) quản lý checkpoint, tiếp tục và bàn giao. Tiến độ, phê duyệt phạm vi, nghiệm thu và phát hành là các sự kiện riêng. |
| Kiểm chứng, bằng chứng và adapter | Các engine kiểm chứng, benchmark, kiểm soát tiến trình, đóng gói và cài đặt giữ điểm vào và trách nhiệm quản lý bằng chứng. Quy trình độc lập dùng các điểm vào cục bộ được hỗ trợ. |
| Lịch sử | Có thể đọc [Changelog](../../management/context/archive/changelog.md), chỉ mục theo ngày, liên kết bằng chứng gốc và hồ sơ đã lưu. [Manifest nhập liệu](../../management/context/migration-manifest.json) gắn mỗi tệp với nguồn và ghi nhận gói Git phục hồi đã đối chiếu từng byte. [Giấy phép Context](../../management/context/LICENSE) |

Markdown trong Git là nguồn chuẩn của kế hoạch và dữ liệu nhiệm vụ. Lõi Rust đọc dữ liệu cục bộ và cung cấp cùng kết quả truy vấn dưới dạng dễ đọc và JSON.

## Đọc và kiểm tra bằng Python

Chạy từ checkout CIRNET Testing với Python 3.10 trở lên và thư viện chuẩn.

```powershell
python -I -B management/records.py get NV-004
python -I -B management/records.py get DEC-008
python -I -B management/records.py history 2026-12-07
python -I -B management/records.py validate
python -I -B management/records.py validate --verify-import
```

Mỗi ID phân giải đến đúng một hồ sơ. Lệnh kiểm tra đối chiếu vị trí theo vòng đời, liên kết cục bộ và mã băm kho lịch sử. Tùy chọn kiểm tra nhập liệu đối chiếu thêm mã băm ban đầu của hồ sơ đang hoạt động. Các phép kiểm chạy trên cây tệp cục bộ. Context CLI gốc kiểm tra snapshot đã commit của chính nó.

## Ranh giới Task Engine

[Task Engine native](../../management/task-engine-poc/Cargo.toml) mở rộng crate Giai đoạn 2 tại đường dẫn hiện có. Engine đọc các đối tượng Git gốc của `management/context/` từ mã commit chính xác gồm 40 ký tự hệ thập lục phân có sẵn cục bộ trong worktree CIRNET Testing được chọn. Engine kiểm tra manifest nhập liệu, giấy phép Context, danh sách tệp và nội dung kho lịch sử đã niêm phong trước khi xác thực hồ sơ và trả kết quả. Trình đọc dùng Git object cục bộ và vô hiệu hóa kết nối tới remote. [Nguồn upstream và thông báo giấy phép](../../management/task-engine-poc/PROVENANCE.md)

| Ranh giới | Hợp đồng |
| --- | --- |
| Lập kế hoạch và tương thích | Lõi mô hình hóa Dự án → Lộ trình → Milestone → Đặc tả → Kế hoạch → Nhiệm vụ, với tham chiếu repository và phụ thuộc tường minh. Mỗi ID CIRNET ổn định có đúng một hồ sơ Markdown. Nhiệm vụ, quyết định và vấn đề đã nhập giữ nguyên vòng đời và nguồn gốc ghi nhận. Các liên kết kế hoạch, repository, phạm vi được phép ghi và phụ thuộc còn thiếu được báo là chưa xác định. |
| Thực thi và nghiệm thu | Task Continuity quản lý tiến độ thực thi. Phê duyệt phạm vi, nộp bằng chứng và nghiệm thu của chủ dự án là các sự kiện riêng. Hồ sơ hoàn thành đã nhập mà thiếu bằng chứng nghiệm thu đã xác minh mang trạng thái `completion-unverified` và không đáp ứng điều kiện phụ thuộc. Công việc tiên quyết bị hủy cần có nhiệm vụ thay thế được phê duyệt tường minh và đã xác minh nghiệm thu. |
| Trạng thái sẵn sàng | Lõi xác thực toàn bộ tập hồ sơ trước khi lọc. Metadata sai, ID trùng, tham chiếu không hợp lệ, tự phụ thuộc và chu trình đều gây lỗi. Nhiệm vụ đủ điều kiện khi đã xác minh phê duyệt phạm vi và thỏa điều kiện nghiệm thu của các công việc tiên quyết, kể cả ở cấp milestone. `next` chọn số thứ tự milestone nhỏ nhất, sau đó chọn mức ưu tiên số nhỏ nhất, rồi chọn ID nhiệm vụ đầu tiên theo thứ tự từ điển. |
| Milestone và công việc đang thực hiện | Tóm tắt milestone thống kê số nhiệm vụ đã nghiệm thu và đang review. Hồ sơ đang thực hiện hiện trạng thái `continuity` và hướng Agent đến checkpoint hiện có. Hồ sơ đang review nằm ngoài lựa chọn công việc mới. |

### CLI native

Chạy từ checkout CIRNET Testing với toolchain Rust được hỗ trợ và thư mục đích Cargo bên ngoài repository. Các lệnh sau dùng commit mốc Giai đoạn 2 để xem dữ liệu đã nhập trong kho chuẩn bị.

```powershell
$env:CARGO_TARGET_DIR = Join-Path ([IO.Path]::GetTempPath()) 'cirnet-task-target'
$engine = 'management/task-engine-poc/Cargo.toml'
$source = @('--json', '--repo', (Get-Location).Path, '--rev', 'a0ba3a4d7ad0f8928ce0f7d34953fad27f1c1f98')
cargo run --offline --locked --manifest-path $engine -- @source validate
cargo run --offline --locked --manifest-path $engine -- @source explain NV-005
cargo run --offline --locked --manifest-path $engine -- @source context NV-005
cargo run --offline --locked --manifest-path $engine -- @source next
```

Đặt `--json` đầu tiên để nhận kết quả JSON có tính xác định theo `schemaVersion: 1` với `revision`, `authority` và `result`. Bỏ tùy chọn này để nhận định dạng dễ đọc. Mã thoát `0` báo thành công, kể cả khi `next` trả về `null` vì không có nhiệm vụ đủ điều kiện. Mã thoát `2` báo lỗi qua stderr.

Với hồ sơ repository có cấu trúc, đặt `--bind ID PATH` sau `--rev FULL_COMMIT` và trước lệnh truy vấn để kiểm tra liên kết cục bộ. Đường dẫn phải là gốc worktree Git có origin HTTPS và revision HEAD chính xác như trong hồ sơ. Phép kiểm dùng metadata Git cục bộ. Phê duyệt và các liên kết chưa xác định của dữ liệu đã nhập tiếp tục thuộc thẩm quyền Context hiện hành.

| Lệnh | Kết quả |
| --- | --- |
| `project`, `bindings`, `roadmap`, `milestones`, `specs`, `plans`, `plan ID` | Xem hồ sơ lập kế hoạch, tham chiếu nguồn và liên kết repository. |
| `tasks [--state STATE]`, `task ID`, `record ID`, `ready`, `blocked`, `in-review` | Liệt kê hoặc xem công việc hiện tại và lịch sử. Bộ lọc trạng thái cũng nhận `continuity`, `accepted`, `cancelled` và `completion-unverified`. |
| `explain ID`, `next`, `context ID`, `validate` | Xem phụ thuộc và lý do bị chặn, chọn công việc, lấy tham chiếu thực thi hoặc xác thực kho hồ sơ. |

Xem `plan ID`, chọn bằng `next` rồi lấy `context ID`. Mỗi tham chiếu cung cấp revision, đường dẫn tương đối trong kho, SHA-256 và tên các mục có liên quan nếu có. Dùng `git show "<revision>:management/context/<source.path>"` cho hồ sơ đã commit hoặc mở `generations/<revision>/files/<source.path>` trong fixture. Xác minh mã băm hồ sơ và đọc các mục được nêu để có đầy đủ yêu cầu, ràng buộc, phần loại trừ, tham chiếu kỹ thuật, tiêu chí nghiệm thu và Rules, Skills áp dụng. Kiểm tra liên kết repository, phạm vi được phép ghi, phê duyệt, bằng chứng, điều kiện dừng và checkpoint Task Continuity nếu có trước khi bắt đầu công việc đã được cấp quyền. Bản nhập liệu đã commit còn các liên kết chưa xác định và báo không có nhiệm vụ đủ điều kiện. Kết quả `staged-read-only` hướng Agent về nguồn thẩm quyền Context hiện hành.

### Giao dịch trên fixture giả lập

Tạo fixture tại đường dẫn mới dạng `fixture-<lowercase-name>` bên dưới thư mục tạm của hệ điều hành, bên ngoài các checkout Git. Kế hoạch kèm theo có hai liên kết repository giả lập. `FIX-DEPENDENT` đủ điều kiện sau khi kết quả hoàn thành của `FIX-PREREQUISITE` được nghiệm thu.

```powershell
$fixture = Join-Path ([IO.Path]::GetTempPath()) ('fixture-' + [guid]::NewGuid().ToString('N'))
cargo run --offline --locked --manifest-path $engine -- --json fixture-init $fixture
cargo run --offline --locked --manifest-path $engine -- --json --fixture $fixture plan FIX-PLAN
cargo run --offline --locked --manifest-path $engine -- --json --fixture $fixture next
cargo run --offline --locked --manifest-path $engine -- --json --fixture $fixture context FIX-PREREQUISITE
```

| Cú pháp sau `--fixture PATH` | Kết quả |
| --- | --- |
| `preview REV (OP PATH EXPECTED_SHA256_OR_NONE INPUT_FILE)+` | Xác thực và hiển thị chính xác thay đổi hồ sơ, mã băm cũ, mã băm mới, tham chiếu hồ sơ bị ảnh hưởng và nội dung biên nhận bắt buộc. |
| `apply REV APPROVAL_ID (OP PATH EXPECTED_SHA256_OR_NONE INPUT_FILE)+` | Xác thực lại cùng yêu cầu và công bố thay đổi bằng biên nhận khớp của chủ fixture. |
| `recover` | Xử lý lần công bố đang chờ hoặc báo xung đột. |

Dùng `create`, `edit` hoặc `transition` cho `OP`. Dùng revision hiện tại của fixture, đường dẫn tương đối trong kho, mã băm hồ sơ dự kiến chính xác (`none` khi tạo mới) và tệp đầu vào UTF-8. Sau khi duyệt đúng bản xem trước, chủ fixture đặt nội dung `requiredOwnerReceiptBytes` qua kênh ngoài CLI tại `owner-approvals/<approval-id>.txt` và giữ nguyên byte LF. Biên nhận ràng buộc định danh fixture và mã băm bản xem trước. ID phê duyệt chỉ dùng để tìm biên nhận đó.

Phê duyệt phạm vi và nghiệm thu fixture dùng hồ sơ riêng trong `receipts/`. Phê duyệt phạm vi ràng buộc chính xác các byte của hồ sơ và mã băm tổng hợp từ các hồ sơ kế hoạch, đặc tả, milestone, lộ trình, dự án và repository áp dụng. Biên nhận nghiệm thu ràng buộc các byte của nhiệm vụ, phạm vi đã duyệt và bằng chứng đã nộp trước đó. Phạm vi đã nghiệm thu là bất biến. Các biện pháp này dựa vào chủ fixture cục bộ đáng tin cậy và các tiến trình phối hợp. Chúng không cung cấp xác thực độc lập người duyệt hay bảo vệ trước chương trình độc hại dùng chung tài khoản hệ điều hành.

Giao dịch dùng khóa hệ điều hành với thời gian chờ hữu hạn, xác thực lại yêu cầu khi đang giữ khóa và ghi lại thao tác, đường dẫn bị ảnh hưởng, mã băm trước và sau cùng tham chiếu phê duyệt. Engine công bố một thế hệ dữ liệu đã niêm phong bằng cách chuyển `CURRENT` nguyên tử trên hệ thống tệp cục bộ của fixture. `recover` kiểm tra `PENDING`, hoàn tất lần công bố hợp lệ đã được cấp quyền hoặc bỏ ý định đang chờ nếu biên nhận bị gỡ trước khi công bố. Trạng thái xung đột hoặc hư hỏng cần được rà soát. Các bảo đảm này áp dụng cho tiến trình đọc, ghi có phối hợp và các thao tác hệ thống tệp cục bộ được hỗ trợ. Khả năng duy trì dữ liệu khi mất điện và công bố vào Context lưu trong Git nằm ngoài phạm vi fixture.

## Thực thi Agent có kiểm soát

Giao diện được duy trì cho fixture cô lập và đánh giá Agent được cấp quyền riêng.

[Bộ điều phối thực thi](../../scripts/task-execution.ps1) dùng kết quả chọn nhiệm vụ và ngữ cảnh thực thi của engine native. `Providers` chỉ dò danh tính và khả năng CLI thật. `Handoff` trả ngữ cảnh chỉ đọc tại commit chính xác. Codex và Claude Code dùng bàn giao Task Continuity cùng loại Agent khi chưa xác minh được giới hạn quyền của provider. Bộ điều phối dựa vào tệp thực thi cục bộ đáng tin cậy. Cờ CLI hoặc mã thoát không xác lập quyền thực thi.

| Thao tác | Kết quả |
| --- | --- |
| `Providers` | Báo độ sẵn có, phiên bản và các cờ CLI đã quan sát. |
| `Handoff` | Đọc ngữ cảnh đã ghim để bàn giao có thẩm quyền trong cùng loại Agent. Dùng `-Repository`, `-Revision` và `-TaskId` nếu cần. |
| `Prepare` cho fixture | Chọn việc đủ điều kiện hoặc checkpoint đang dang dở và mô tả chính xác biên nhận thực thi. |
| `Step` cho fixture | Chạy một bước triển khai hoặc kiểm chứng giả lập có giới hạn. Dùng lại cùng nhiệm vụ Task Continuity khi tiếp tục. |
| `Reconcile -ConfirmStopped` cho fixture | Đối chiếu cùng checkpoint khi chủ fixture xác nhận bước sửa đã dừng và kết quả đúng phạm vi đã có sẵn. |
| `Progress` cho fixture | Khôi phục trạng thái nhiệm vụ, kế hoạch và milestone từ quan sát máy, checkpoint và hồ sơ nghiệm thu riêng. |

Thao tác fixture nhận tệp thực thi `-Engine` đáng tin cậy, thư mục `-Fixture` cách ly, `-BindingsFile` và `-AgentFamily`. Tạo fixture bằng `fixture-init PATH --execution-bases RULES_COMMIT CONSUMER_COMMIT`, với HEAD chính xác của hai repository dùng một lần đặt cạnh fixture dưới thư mục tạm hệ điều hành. JSON liên kết v1 có `schemaVersion: 1` và trường `worktrees` ánh xạ `FIX-RULES` và `FIX-CONSUMER` sang đường dẫn tuyệt đối. Hai origin cục bộ là `https://fixture.invalid/rules` và `https://fixture.invalid/consumer`. Kịch bản kiểm thử có thể chạy lại cung cấp fixture và minh họa biên nhận, phục hồi.

```powershell
./scripts/task-execution.ps1 -Action Providers -AgentFamily codex
./scripts/task-execution.ps1 -Action Progress -Engine $binary -Fixture $fixture -BindingsFile $bindings
./tests/execution/workflow.tests.ps1 -Engine $binary
```

JSON dùng schema phiên bản 1. Thêm `-Human` để xem dạng dễ đọc. Chủ fixture đặt biên nhận chính xác từ `Prepare` bằng thao tác riêng. `Step` đối chiếu biên nhận, mã băm ngữ cảnh, worktree hiện tại và checkpoint trước khi chạy. Bước triển khai và kiểm chứng có một lần chạy mỗi bước. Khi không có kết quả hoặc bị gián đoạn, cần đối chiếu lại. `-Cancel` dừng trước khi khởi chạy. Nếu ngắt đang chạy, cơ chế dọn tiến trình hiện có xử lý việc kết thúc. Fixture và hai worktree dùng khóa cục bộ có thời gian chờ hữu hạn.

Sau triển khai đã quan sát, trạng thái là `verification-pending`. Lệnh `Step` tiếp theo kiểm chứng mà không lặp sửa đổi, rồi dừng ở `awaiting-review`. Chủ fixture dùng giao dịch riêng của Phase 3 để nộp bằng chứng và nghiệm thu điều kiện tiên quyết. Lần gọi tiếp theo mới có thể chọn nhiệm vụ phụ thuộc. Số nhiệm vụ đã kiểm chứng kỹ thuật và đã nghiệm thu được báo riêng. Tự động hóa chỉ ghi các tệp đã chỉ định trong fixture dùng một lần. [Task Continuity và bàn giao](distribution.md#task-continuity) · [Kịch bản fixture](../../tests/execution/workflow.tests.ps1)

## Quản lý chất lượng hợp nhất

[CLI chất lượng](../../scripts/task-quality.ps1) xuất JSON schema phiên bản 1. Lệnh đọc danh mục adapter native và dùng lại lớp kiểm tra Git, Task Continuity, provider và benchmark hiện có. Thêm `-Human` để xem tóm tắt. ID kiểm tra, ID tiêu chí và đường dẫn Git phân biệt hoa thường. Các kiểm tra sắp theo ID, còn từng mục thay đổi Git giữ lớp nguồn và hai đầu đường dẫn khi đổi tên. Bằng chứng, số đo hoặc phạm vi tùy chọn dùng `null` khi thiếu. Yêu cầu bị từ chối trả mã `2` và chẩn đoán `BLOCKED`. Một lần đọc thành công vẫn có thể chứa kết quả `FAIL`, `NOT_RUN` hoặc `BLOCKED`.

| Thao tác | Kết quả |
| --- | --- |
| `Tools` | Danh mục native, phiên bản phát hiện được, điều kiện và lệnh xem trước. |
| `Plan` | Thay đổi, thành phần, kiểm tra bắt buộc, kiểm tra không bị ảnh hưởng và ảnh hưởng chưa rõ. Dùng commit chính xác với `-Baseline` và `-Candidate`. Chỉ thêm `-IncludeWorktree` cho HEAD của candidate. |
| `Normalize` | Đọc kết quả `-Tool` qua `-ArtifactPath` và `-ArtifactSha256`. Giữ danh tính tệp gốc và phân biệt tính nhất quán định dạng với kết quả thực thi đã quan sát. |
| `Applicability` | So sánh đầu vào kỳ vọng và đã ghi trong JSON v1 được ghim. Trả khả năng áp dụng và lý do. |
| `Prepare` / `Execute` | Xem trước hoặc chạy một `-CheckId` giả lập được hỗ trợ. Chủ fixture cung cấp biên nhận chính xác từ bản xem trước bằng thao tác riêng. |
| `Report` | Kết quả của các kiểm tra bắt buộc, quan sát gốc, khả năng áp dụng, trạng thái review và ba miền kiểm thử, benchmark phần mềm và Agent. |

```powershell
./scripts/task-quality.ps1 -Action Tools -Engine $binary -Repository $repo
./scripts/task-quality.ps1 -Action Plan -Repository $repo -Baseline $base -Candidate $head -IncludeWorktree
./scripts/task-quality.ps1 -Action Report -Engine $binary -Repository $repo -Baseline $base -Candidate $head
./tests/quality/workflow.tests.ps1 -Engine $binary
```

Tùy chọn `-RequirementsPath` và `-RequirementsSha256` ghim đối tượng v1 có mảng `requiredChecks`. Mỗi mục có `id` và `criterionIds`. Nghĩa vụ bắt buộc chưa có ánh xạ vẫn hiển thị là còn thiếu. Bản xem trước lệnh của chủ repository không cấp quyền chạy hay loại bỏ phần phạm vi chưa rõ.

`Report` nhận `-TaskId` và `-ManagementRevision` để truy chiếu nhiệm vụ, kế hoạch và milestone đã ghim, và `-ProgressFixture` cùng `-ProgressBindingsFile` để lấy tiến độ Phase 4 hiện có. Có thể đọc claim nghiêm ngặt qua kết quả `report-claim` và checkpoint đã ghim. Dùng `-ClaimCheckId` để liên kết với nghĩa vụ đã biết khi candidate và ánh xạ tiêu chí đã niêm phong cùng khớp. `-SoftwareReportPath` cùng `-SoftwareReportSha256` đọc số đo workload của chủ repository. `-AgentSessionPath` cùng `-AgentManifestSha256` đọc preview hoặc phiên đã ghim. Phiên hoàn tất còn cần `-AgentSummarySha256`, phiên có review độc lập cung cấp `-AgentEvidenceIndexSha256` và `-AgentQualityReportSha256`.

Các giá trị `applicable`, `stale`, `incompatible`, `incomplete` và `unavailable` tách khỏi kết quả kỹ thuật gốc. Muốn dùng lại bằng chứng, phải xác minh đúng phép kiểm, các tiêu chí được bao phủ, đầu vào, công cụ và môi trường. Khi revision nguồn đổi, đầu vào liên quan vẫn có thể tương đương. Nghiệm thu nằm ở hồ sơ quản lý riêng. Báo cáo giữ bằng chứng ở vị trí do chủ sở hữu quản lý và tham chiếu bằng mã băm hoặc danh tính Task Continuity hiện hành.

## Bảng điều khiển Qt

Bảng điều khiển đọc một snapshot Rules chính xác cùng bản nhập Context đang
ở trạng thái chuẩn bị. Dùng checkout CIRNET Testing đáng tin cậy, bản build
cirnet-task hiện có và PowerShell 7.2 trở lên. Build với Qt 6.5+ Widgets,
C++20 và CMake 3.22+. Bật kiểm thử khi có thành phần Qt Test.

```powershell
cmake -S desktop -B $build "-DCMAKE_PREFIX_PATH=$qt" -DBUILD_TESTING=ON
cmake --build $build --config Release
ctest --test-dir $build -C Release --output-on-failure
./desktop/tests/read-core.tests.ps1 -Engine $binary
& $dashboard --repository $repo --revision $head --engine $binary --pwsh $pwsh
```

Dùng bộ Qt runtime tương ứng với trình biên dịch đã build. Trên Windows, thêm
thư mục bin của Qt vào PATH của phiên làm việc rồi mở cirnet-dashboard.exe từ
thư mục đầu ra. Chọn thư mục Qt, thư mục đầu ra, đường dẫn tệp thực thi và commit
CIRNET Testing chính xác trên máy cục bộ cho các biến trong ví dụ.

Dùng `--verification-storage <path>` để chọn thư mục bằng chứng cục bộ
theo đường dẫn tuyệt đối nằm ngoài worktree Git cho các lượt chạy độc lập.
CLI nhận cùng thư mục qua `-StorageRoot`.

Bảng điều khiển mở trang tổng quan của không gian làm việc đã ghim. Các thẻ chỉ
số, tiến độ mốc và phân bố nhiệm vụ phản ánh snapshot đã commit. Các mục chất
lượng và đo kiểm dùng hồ sơ bằng chứng đã chọn, đồng thời hiển thị khi chưa có
số đo hoặc dữ liệu lịch sử.

Trong Cài đặt, duyệt đến đường dẫn cục bộ đáng tin cậy hoặc điền các mục còn
trống bằng đường dẫn đề xuất. Dùng HEAD hiện tại để điền commit cục bộ chính xác,
sau đó chọn Áp dụng. Cài đặt cũng lưu giao diện sáng hoặc tối, tiếng Anh hoặc
tiếng Việt, cỡ chữ và tùy chọn làm mới màn hình đang mở. Dùng Ctrl+B để thu gọn
thanh bên, Ctrl+F để tìm nhiệm vụ hoặc tài liệu và F5 để làm mới. Nhấp đúp vào
nhiệm vụ hoặc tài liệu để đọc nguồn đã ghim. Dùng Hủy làm mới để dừng yêu cầu
đang chạy. Khi làm mới màn hình thất bại, quan sát trước đó được đánh dấu đã cũ.

Hồ sơ JSON cục bộ phiên bản 1 có thể được chọn qua --profile và cung cấp:

- contextRepository, checkpointRoot và checkpointTask để xem liên kết kho mã,
  tìm và kiểm chứng checkpoint Continuity ở chế độ chỉ đọc.
- qualityRepository, qualityBaseline và qualityCandidate cho kế hoạch và báo cáo
  chất lượng hiện có. Mặc định dùng checkout CIRNET Testing và snapshot đã chọn cho kho
  mã và candidate. Trường Requirements và Claim đã ghim theo tham số CLI
  chất lượng ở phần trên. ClaimResultPath là đường dẫn tương đối trong kho
  chất lượng đã chọn. Review claim nghiêm ngặt từ checkout chứa trình kiểm
  chứng gốc nếu checkpoint đã ghim đường dẫn đó.
- SoftwareReportPath và SoftwareReportSha256, AgentSessionPath và
  AgentManifestSha256 cùng các trường tùy chọn AgentSummarySha256,
  AgentEvidenceIndexSha256 và AgentQualityReportSha256. Chọn bằng chứng hiện có
  và SHA-256 chính xác. Có thể chọn artifact adapter đã chuẩn hóa qua Tool,
  ArtifactPath và ArtifactSha256 theo hợp đồng chất lượng hiện hành.
- fixture và fixtureBindings dành cho fixture cô lập của engine và các liên kết
  thực thi hiện có. Chọn rõ --fixture cho từng phiên chạy ứng dụng.

Lưu hồ sơ trong vùng lưu trữ cục bộ đã được duyệt. Cầu nối chỉ đọc chấp nhận
danh sách truy vấn cố định và trả JSON có phiên bản, kho mã, revision, chế độ,
hồ sơ và thời điểm quan sát. Task Engine quản lý kế hoạch, phụ thuộc, điều kiện
bắt đầu và hồ sơ chuẩn bị. Task Continuity quản lý trạng thái checkpoint.
Các lệnh thực thi và chất lượng chịu trách nhiệm thăm dò Agent và diễn giải
bằng chứng. Phát hành, nghiệm thu của chủ dự án, tính áp dụng của bằng chứng,
kiểm chứng và tiến độ là các trường nguồn riêng. Bảng điều khiển chỉ lưu tùy
chọn hiển thị và tham số kết nối cục bộ.

Giao diện Qt lịch sử tại commit 52c163e638578bc8f8afe03b3d7bf7e2c0d21b8c là
tham chiếu cho thanh bên, vùng nội dung và thiết lập giao diện. Mã và tài nguyên
trong desktop được viết độc lập cho checkout này.

## Pilot Phase 7 và các cổng quản trị

Giai đoạn 7 đánh giá cài đặt và phục hồi Windows có giám sát từ gói vận
hành đã review. Fixture và Task Engine hiện có giữ bằng chứng và mô hình
cấp quyền tương ứng. Task Continuity giữ định danh nhiệm vụ và niêm phong
gốc. Kết quả kỹ thuật và nghiệm thu là hai hồ sơ riêng.

Kho GitHub hiện tại là [CIRNET Testing](https://github.com/cirnetlab/cirnet-testing)
(ID `1449897513`). URL cũ chỉ cùng kho mã. Dùng tên và đường dẫn checkout
cục bộ đã xác minh. Việc tìm checkpoint và artifact chấp nhận cả hai origin
và dùng namespace gốc. Hồ sơ lịch sử giữ ID kho và tham chiếu đã ghi.

Rà soát trình tự migration có thể hoàn nguyên trước khi đổi định danh. Giữ
Context làm nguồn thẩm quyền trong lúc chuẩn bị và diễn tập. DEC-001, DEC-003
và DEC-008 giữ hiệu lực đến khi chủ dự án quyết định rõ. Kiểm tra đích cục bộ
và định danh kho GitHub trước khi phê duyệt. Kiểm chứng seal của checkpoint,
Task Key, liên kết kho mã và đường dẫn artifact trước khi di chuyển kho lưu
trữ hoặc worktree. Duyệt riêng việc kích hoạt quản trị, phát hành, đổi tên,
di chuyển và ngừng dùng Context. Diễn tập trong môi trường cô lập và duy
trì một kho hồ sơ chuẩn có quyền ghi khi chuyển giao được phê duyệt.

## Lộ trình

Các giai đoạn triển khai toolkit trước đây

1. Nền tảng sạch và lưu trữ Context.
2. Lập kế hoạch và quản lý nhiệm vụ.
3. Thực thi và theo dõi tiến độ Agent.
4. Kiểm thử, benchmark và bằng chứng.
5. Qt Dashboard.
6. Thí điểm và chuyển đổi cuối.


<!-- source: en/docs/development-management.md -->
<!-- source-sha256: 2b192aa47ac712129e0a8a4d9007808b7a93aec882f14f6f521cec90b7fd20e7 -->
