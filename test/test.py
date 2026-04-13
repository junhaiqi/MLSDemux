from pod5 import Reader, Writer

input_pod5 = "../../../BenchmarkingOfMLSDemux/Data/WDXTestSet_WDX2_rna004_v0_4_4.pod5"
output_pod5 = "test.pod5"

count = 0

with Writer(output_pod5) as writer:
    _path = f'{input_pod5}'
    with Reader(_path) as reader:
        for record in reader.reads():
            writer.add_read(record.to_read())
            count += 1
            if count == 100:
                break

print(f"Extracted {count} reads.")