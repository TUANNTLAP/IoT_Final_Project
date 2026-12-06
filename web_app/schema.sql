-- Schema cho hệ thống IoT Monitor (Câu 1 - Điểm cộng 1 & 2 + hỗ trợ mục F Cloud DB)
-- Chạy toàn bộ file này trong SQL Editor của Supabase (idempotent).

CREATE TABLE IF NOT EXISTS public.sensor_measurements (
    id BIGSERIAL PRIMARY KEY,
    recorded_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    device_name TEXT NOT NULL DEFAULT 'IOT-N01',
    device_id SMALLINT NOT NULL DEFAULT 1,
    seq SMALLINT NOT NULL,
    status SMALLINT NOT NULL DEFAULT 0,
    tc_temp DOUBLE PRECISION,
    heart_rate SMALLINT,
    spo2 DOUBLE PRECISION,
    rssi SMALLINT,
    raw_hex TEXT,
    source TEXT NOT NULL DEFAULT 'ble'
);

CREATE INDEX IF NOT EXISTS idx_sensor_measurements_recorded_at
    ON public.sensor_measurements (recorded_at DESC);

ALTER TABLE public.sensor_measurements ENABLE ROW LEVEL SECURITY;

DROP POLICY IF EXISTS "Allow anon select sensor_measurements" ON public.sensor_measurements;
CREATE POLICY "Allow anon select sensor_measurements"
    ON public.sensor_measurements
    FOR SELECT
    TO anon, authenticated
    USING (true);

DROP POLICY IF EXISTS "Allow anon insert sensor_measurements" ON public.sensor_measurements;
CREATE POLICY "Allow anon insert sensor_measurements"
    ON public.sensor_measurements
    FOR INSERT
    TO anon, authenticated
    WITH CHECK (true);

CREATE OR REPLACE FUNCTION public.analyze_measurements(minutes_back INTEGER DEFAULT 60)
RETURNS JSONB
LANGUAGE sql
STABLE
AS $$
    WITH filtered AS (
        SELECT *
        FROM public.sensor_measurements
        WHERE (
            minutes_back IS NULL
            OR minutes_back <= 0
            OR recorded_at >= NOW() - make_interval(mins => minutes_back)
        )
    )
    SELECT jsonb_build_object(
        'total_samples', COUNT(*),
        'first_recorded_at', MIN(recorded_at),
        'last_recorded_at', MAX(recorded_at),
        'tc_temp', jsonb_build_object(
            'count', COUNT(tc_temp),
            'min', CASE WHEN COUNT(tc_temp) > 0 THEN ROUND(MIN(tc_temp)::numeric, 2) ELSE NULL END,
            'max', CASE WHEN COUNT(tc_temp) > 0 THEN ROUND(MAX(tc_temp)::numeric, 2) ELSE NULL END,
            'avg', CASE WHEN COUNT(tc_temp) > 0 THEN ROUND(AVG(tc_temp)::numeric, 2) ELSE NULL END,
            'stddev', CASE WHEN COUNT(tc_temp) > 1 THEN ROUND(STDDEV_POP(tc_temp)::numeric, 2) WHEN COUNT(tc_temp) = 1 THEN 0.0 ELSE NULL END
        ),
        'heart_rate', jsonb_build_object(
            'count', COUNT(heart_rate),
            'min', CASE WHEN COUNT(heart_rate) > 0 THEN ROUND(MIN(heart_rate)::numeric, 1) ELSE NULL END,
            'max', CASE WHEN COUNT(heart_rate) > 0 THEN ROUND(MAX(heart_rate)::numeric, 1) ELSE NULL END,
            'avg', CASE WHEN COUNT(heart_rate) > 0 THEN ROUND(AVG(heart_rate)::numeric, 1) ELSE NULL END,
            'stddev', CASE WHEN COUNT(heart_rate) > 1 THEN ROUND(STDDEV_POP(heart_rate)::numeric, 1) WHEN COUNT(heart_rate) = 1 THEN 0.0 ELSE NULL END
        ),
        'spo2', jsonb_build_object(
            'count', COUNT(spo2),
            'min', CASE WHEN COUNT(spo2) > 0 THEN ROUND(MIN(spo2)::numeric, 1) ELSE NULL END,
            'max', CASE WHEN COUNT(spo2) > 0 THEN ROUND(MAX(spo2)::numeric, 1) ELSE NULL END,
            'avg', CASE WHEN COUNT(spo2) > 0 THEN ROUND(AVG(spo2)::numeric, 1) ELSE NULL END,
            'stddev', CASE WHEN COUNT(spo2) > 1 THEN ROUND(STDDEV_POP(spo2)::numeric, 1) WHEN COUNT(spo2) = 1 THEN 0.0 ELSE NULL END
        )
    )
    FROM filtered;
$$;

GRANT USAGE ON SCHEMA public TO anon, authenticated;
GRANT SELECT, INSERT ON public.sensor_measurements TO anon, authenticated;
GRANT USAGE, SELECT ON SEQUENCE public.sensor_measurements_id_seq TO anon, authenticated;
GRANT EXECUTE ON FUNCTION public.analyze_measurements(INTEGER) TO anon, authenticated;
